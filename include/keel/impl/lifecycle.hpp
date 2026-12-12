// Running steps on threads: a component's own thread (Worker) and the scheduler (Schedule).
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <string_view>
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

// The thread of one keel::own_thread component, kept from before its constructor until after its
// destructor. It runs one task at a time; the component's steps never overlap.
class Worker {
public:
    Worker() {
        if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
        thread_ = std::thread([this] { loop(); });
    }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    ~Worker() {
        {
            const std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_all();
        thread_.join();
    }

    // Runs task(arg) on the thread; the previous task has finished.
    void post(void (*task)(void*), void* arg) noexcept {
        {
            const std::lock_guard lock(mutex_);
            task_ = task;
            arg_ = arg;
            busy_ = true;
        }
        changed_.notify_all();
    }
    void wait() noexcept {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return !busy_; });
    }
    // Runs fn() on the thread and waits for it; fn doesn't throw.
    template <class Fn>
    void call(Fn& fn) noexcept {
        post([](void* f) { (*static_cast<Fn*>(f))(); }, &fn);
        wait();
    }

private:
    void loop() {
        std::unique_lock lock(mutex_);
        for (;;) {
            changed_.wait(lock, [this] { return stopping_ || task_ != nullptr; });
            if (task_ == nullptr) return;  // stopping, nothing pending
            void (*task)(void*) = std::exchange(task_, nullptr);
            void* arg = arg_;
            lock.unlock();
            task(arg);  // doesn't throw
            lock.lock();
            busy_ = false;
            changed_.notify_all();
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    void (*task_)(void*) = nullptr;
    void* arg_ = nullptr;
    bool busy_ = false;
    bool stopping_ = false;
    std::thread thread_;  // last: started once the rest is ready
};

// Where a step runs: the calling thread, any thread of the pool (keel::parallel), or the
// component's own thread (keel::own_thread).
enum class Where : unsigned char { local, pool, pinned };

// What one phase runs: steps 0..size()-1, in construction order. Step i waits for the earlier
// steps j with waitsFor(i, j).
struct Steps {
    virtual std::size_t size() const noexcept = 0;
    virtual Where where(std::size_t i) const noexcept = 0;
    virtual Worker* worker(std::size_t i) const noexcept = 0;  // for Where::pinned
    virtual bool waitsFor(std::size_t i, std::size_t j) const noexcept = 0;
    virtual void run(std::size_t i) = 0;  // may throw

protected:
    ~Steps() = default;
};

// Runs one phase. Without threads: in order on the calling thread, stopping at the first throw.
// With threads (see docs/execution-policies.md): pinned steps on their workers, pool steps on helper threads
// and the calling thread, local steps on the calling thread. status_, error_ and failed_ only
// under mutex_. A step is marked done under mutex_ and starts only after reading its dependencies
// done under mutex_, so a dependency's step happens-before its dependents'. No deadlock: the
// graph is acyclic, and a waiting thread only waits for steps that some other thread can take.
class Schedule {
public:
    explicit Schedule(Steps& steps)
        : steps_(steps), size_(steps.size()), dependencies_(size_), status_(size_, Status::pending), tasks_(size_) {
        for (std::size_t i = 0; i < size_; ++i) {
            for (std::size_t j = 0; j < i; ++j) {
                if (steps_.waitsFor(i, j)) dependencies_[i].push_back(j);
            }
            tasks_[i] = Task{this, i};
        }
        for (std::size_t i = size_; i-- > 0;) {  // what a threaded step waits for, directly or not
            if (steps_.where(i) == Where::local && feedsThreads_[i] == 0) continue;
            for (std::size_t j : dependencies_[i]) feedsThreads_[j] = 1;
        }
    }
    Schedule(const Schedule&) = delete;
    Schedule& operator=(const Schedule&) = delete;

    // Every thread is done with the phase when this returns or throws.
    void run() {
        std::size_t pool = 0;
        bool threads = false;
        for (std::size_t i = 0; i < size_; ++i) {
            const Where w = steps_.where(i);
            pool += w == Where::pool ? 1 : 0;
            threads = threads || w != Where::local;
        }
        if (!threads) {
            for (std::size_t i = 0; i < size_; ++i) steps_.run(i);
            return;
        }
        struct Finish {  // also when the calling thread throws (std::mutex::lock can)
            Schedule& s;
            int uncaught = std::uncaught_exceptions();
            ~Finish() { s.finishAll(std::uncaught_exceptions() > uncaught); }
        } finish{*this};
        for (std::size_t i = 0; i < size_; ++i) {
            if (steps_.where(i) != Where::pinned) continue;
            ++posted_;
            steps_.worker(i)->post(&Schedule::runPinned, &tasks_[i]);
        }
        startHelpers(pool);
        take(true);
    }

private:
    enum class Status : unsigned char { pending, running, done };
    struct Task {
        Schedule* schedule;
        std::size_t i;
    };

    // abandoning: the calling thread is leaving by an exception of its own; the others give up.
    void finishAll(bool abandoning) noexcept {
        if (abandoning) {
            const std::lock_guard lock(mutex_);
            failed_ = true;
        }
        changed_.notify_all();
        for (std::thread& t : helpers_) t.join();
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return finished_ == posted_; });
    }

    // One helper per pool step beyond the calling thread, up to the hardware's threads.
    void startHelpers(std::size_t pool) {
        const std::size_t hardware = std::max<std::size_t>(1, std::thread::hardware_concurrency());
        const std::size_t count = std::min(pool, hardware) > 0 ? std::min(pool, hardware) - 1 : 0;
        helpers_.reserve(count);
        for (std::size_t h = 0; h < count; ++h) {
            try {
                if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
                helpers_.emplace_back([this] { take(false); });
            } catch (...) {
                break;  // fewer helpers: the calling thread takes the rest
            }
        }
    }

    static void runPinned(void* arg) {
        const Task& task = *static_cast<Task*>(arg);
        Schedule& s = *task.schedule;
        bool go = false;
        {
            std::unique_lock lock(s.mutex_);
            s.changed_.wait(lock, [&] { return s.failed_ || s.ready(task.i); });
            go = !s.failed_;
            if (go) s.status_[task.i] = Status::running;
        }
        if (go) s.execute(task.i);
        {
            const std::lock_guard lock(s.mutex_);
            ++s.finished_;
        }
        s.changed_.notify_all();
    }

    // The calling thread takes local and pool steps, a helper pool steps only.
    void take(bool calling) {
        for (;;) {
            std::size_t next = size_;
            {
                std::unique_lock lock(mutex_);
                bool more = false;
                changed_.wait(lock, [&] {
                    next = nextFor(calling, more);
                    return failed_ || next != size_ || !more;
                });
                if (failed_ || next == size_) return;
                status_[next] = Status::running;
            }
            execute(next);
        }
    }
    // With mutex_ held: the first ready step this thread may take, preferring one a threaded step
    // waits for; more: one is still pending.
    std::size_t nextFor(bool calling, bool& more) const {
        more = false;
        std::size_t first = size_;
        for (std::size_t i = 0; i < size_; ++i) {
            const Where w = steps_.where(i);
            if (w == Where::pinned || (w == Where::local && !calling) || status_[i] != Status::pending) continue;
            more = true;
            if (!ready(i)) continue;
            if (feedsThreads_[i] != 0) return i;
            if (first == size_) first = i;
        }
        return first;
    }

    void execute(std::size_t i) {
        std::exception_ptr error;
        try {
            steps_.run(i);
        } catch (...) {
            error = std::current_exception();
        }
        {
            const std::lock_guard lock(mutex_);
            if (error) {  // the status stays `running`
                if (i < errorAt_) {  // the first in construction order is rethrown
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

public:
    // The first error in construction order, once run() has returned (every thread is done).
    void rethrow() {
        if (error_) std::rethrow_exception(std::exchange(error_, nullptr));
    }

private:
    Steps& steps_;
    const std::size_t size_;
    std::vector<std::vector<std::size_t>> dependencies_;  // constant: per step, earlier ones it waits for
    std::vector<unsigned char> feedsThreads_ = std::vector<unsigned char>(size_, 0);  // constant after construction
    std::vector<std::thread> helpers_;                    // used by the calling thread only

    std::mutex mutex_;
    std::condition_variable changed_;  // notified after each step finishes
    std::vector<Status> status_;
    std::vector<Task> tasks_;
    std::exception_ptr error_;
    std::size_t errorAt_ = size_;
    std::size_t posted_ = 0;    // pinned steps posted (calling thread only)
    std::size_t finished_ = 0;  // pinned steps finished
    bool failed_ = false;
};

// Runs steps; throws the first error (in construction order) after every thread is done.
inline void runSteps(Steps& steps) {
    Schedule schedule(steps);
    schedule.run();
    schedule.rethrow();
}

}  // namespace detail

}  // namespace keel
