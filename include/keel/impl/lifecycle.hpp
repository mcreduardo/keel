// The lifecycle phases of the Registry, and the scheduler for async components.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "introspection.hpp"
#include "component.hpp"
#include "registry.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace keel {

namespace detail {

// For keel's own tests only: called before each thread keel creates (to simulate a failure).
struct TestHooks {
    void (*beforeThread)() = nullptr;
};
inline TestHooks testHooks;

inline void Registry::stopAll() noexcept {
    for (auto it = components_.rbegin(); it != components_.rend(); ++it) {
        ComponentBase* c = *it;
        if (c == nullptr || c->state_ != ComponentBase::State::started) continue;
        const auto begin = std::chrono::steady_clock::now();
        c->stop();
        record(Phase::stop, c->name_, begin, false);
        c->state_ = ComponentBase::State::ready;
    }
}

// Runs one phase when some component is async (see docs/async.md): one thread per async step,
// the calling thread runs the rest, preferring ready steps an async step waits for.
// status_, error_ and failed_ only under mutex_ (run() reads error_ after joining). A step is
// marked done under mutex_ and starts only after reading its dependencies done under mutex_,
// so a dependency's hook happens-before its dependents'. No deadlock: the graph is acyclic.
class Registry::Schedule {
public:
    Schedule(Registry& registry, Phase phase, Steps& steps)
        : registry_(registry),
          phase_(phase),
          steps_(steps),
          size_(steps.size()),
          async_(size_, 0),
          feedsAsync_(size_, 0),
          dependencies_(size_),
          status_(size_, Status::pending) {
        std::size_t asyncCount = 0;
        for (std::size_t i = 0; i < size_; ++i) {
            async_[i] = steps_.async(i) ? 1 : 0;
            asyncCount += async_[i];
            for (std::size_t j = 0; j < i; ++j) {
                if (steps_.waitsFor(i, j)) dependencies_[i].push_back(j);
            }
        }
        for (std::size_t i = size_; i-- > 0;) {
            if (async_[i] == 0 && feedsAsync_[i] == 0) continue;
            for (std::size_t j : dependencies_[i]) feedsAsync_[j] = 1;
        }
        threads_.reserve(asyncCount);
    }
    Schedule(const Schedule&) = delete;
    Schedule& operator=(const Schedule&) = delete;

    // If run() was left early by its own exception (std::mutex::lock can throw), failed_ tells
    // the waiting threads to give up, then they are joined, so none outlives the phase. After
    // run() returns, every thread has been joined already and setting failed_ changes nothing.
    ~Schedule() {
        {
            const std::lock_guard lock(mutex_);
            failed_ = true;
        }
        changed_.notify_all();
        joinAll();
    }

    void run() {
        for (std::size_t i = 0; i < size_; ++i) {
            if (async_[i] == 0) continue;
            try {
                if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
                threads_.emplace_back([this, i] { runAsync(i); });
            } catch (...) {  // std::system_error: no thread was created
                // Recorded like a call that threw, so that timings() shows the failure.
                registry_.record(phase_, steps_.name(i), std::chrono::steady_clock::now(), true);
                finish(i, std::current_exception());
                break;
            }
        }
        runLocal();
        joinAll();
        if (error_) std::rethrow_exception(error_);
    }

private:
    enum class Status : unsigned char { pending, running, done };

    void runAsync(std::size_t i) {
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [&] { return failed_ || ready(i); });
            if (failed_) return;  // skipped: the phase is over
            status_[i] = Status::running;
        }
        execute(i);
    }

    void runLocal() {
        std::size_t remaining = 0;
        for (std::size_t i = 0; i < size_; ++i) remaining += async_[i] == 0 ? 1 : 0;
        while (remaining > 0) {
            std::size_t next = size_;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] {
                    next = nextLocal();
                    return failed_ || next != size_;
                });
                if (failed_) return;
                status_[next] = Status::running;
            }
            --remaining;
            execute(next);
        }
    }

    void execute(std::size_t i) {
        std::exception_ptr error;
        try {
            steps_.run(i);
        } catch (...) {
            error = std::current_exception();
        }
        finish(i, std::move(error));
    }

    void finish(std::size_t i, std::exception_ptr error) {
        {
            const std::lock_guard lock(mutex_);
            if (error) {  // the status stays `running`
                if (i < errorAt_) {  // the first in init order is rethrown
                    error_ = std::move(error);
                    errorAt_ = i;
                }
                failed_ = true;
            } else {
                status_[i] = Status::done;
            }
        }
        changed_.notify_all();
    }

    bool ready(std::size_t i) const {
        for (std::size_t j : dependencies_[i]) {
            if (status_[j] != Status::done) return false;
        }
        return true;
    }
    // With mutex_ held: the first ready step an async step waits for, else the first ready one.
    std::size_t nextLocal() const {
        std::size_t first = size_;
        for (std::size_t i = 0; i < size_; ++i) {
            if (async_[i] != 0 || status_[i] != Status::pending || !ready(i)) continue;
            if (feedsAsync_[i] != 0) return i;
            if (first == size_) first = i;
        }
        return first;
    }

    void joinAll() {
        for (std::thread& t : threads_) {
            if (t.joinable()) t.join();
        }
    }

    Registry& registry_;
    const Phase phase_;
    Steps& steps_;
    const std::size_t size_;
    std::vector<unsigned char> async_;       // constant after construction
    std::vector<unsigned char> feedsAsync_;  // constant after construction
    std::vector<std::vector<std::size_t>> dependencies_;  // constant: per position, earlier ones it waits for
    std::vector<std::thread> threads_;       // used by the calling thread only

    std::mutex mutex_;
    std::condition_variable changed_;  // notified after each step finishes
    std::vector<Status> status_;
    std::exception_ptr error_;
    std::size_t errorAt_ = size_;
    bool failed_ = false;
};

inline void Registry::runSteps(Phase phase, Steps& steps) {
    bool async = false;
    if (anyAsync()) {
        for (std::size_t i = 0; i < steps.size(); ++i) async = async || steps.async(i);
    }
    if (!async) {  // everything on the calling thread, in init order
        for (std::size_t i = 0; i < steps.size(); ++i) steps.run(i);
        return;
    }
    Schedule schedule(*this, phase, steps);
    schedule.run();
}

// start() of every constructed component.
class Registry::StartSteps final : public Steps {
public:
    explicit StartSteps(Registry& registry) : registry_(registry) {
        built_.reserve(registry.components_.size());
        for (std::size_t k = 0; k < registry.components_.size(); ++k) {
            if (registry.components_[k] != nullptr) built_.push_back(k);
        }
    }
    std::size_t size() const noexcept override { return built_.size(); }
    bool async(std::size_t i) const noexcept override { return startsAsync(*registry_.components_[built_[i]]); }
    bool waitsFor(std::size_t i, std::size_t j) const noexcept override {
        return registry_.ordered(built_[i], built_[j]);
    }
    std::string_view name(std::size_t i) const noexcept override { return registry_.components_[built_[i]]->componentName(); }
    void run(std::size_t i) override { registry_.startOne(*registry_.components_[built_[i]]); }

private:
    Registry& registry_;
    std::vector<std::size_t> built_;  // positions
};

inline void Registry::startOne(ComponentBase& c) {
    const auto begin = std::chrono::steady_clock::now();
    try {
        c.start();
    } catch (...) {
        record(Phase::start, c.name_, begin, true);
        throw;  // unchanged
    }
    record(Phase::start, c.name_, begin, false);
    c.state_ = ComponentBase::State::started;
}

inline void Registry::start() {
    switch (state_.load()) {
        case State::ready:
            break;
        case State::constructing:
            throw Error("keel: start() called before the App was constructed");
        case State::starting:
            throw Error("keel: start() called while start() runs");
        case State::started:
        case State::stopped:
            throw Error("keel: start() can be called only once per App (no restart after stop())");
        case State::failed:
            throw Error("keel: start() after a failed start()");
    }
    state_ = State::starting;
    try {
        StartSteps steps(*this);
        runSteps(Phase::start, steps);
    } catch (...) {
        state_ = State::failed;
        stopAll();  // roll back what was started; the App's destructor destroys the components
        throw;
    }
    state_ = State::started;
}

inline void Registry::stop() noexcept {
    if (state_ != State::started) return;
    state_ = State::stopped;
    stopAll();
}

}  // namespace detail

}  // namespace keel
