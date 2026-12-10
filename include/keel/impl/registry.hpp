// The runtime state of an App (Registry) and the lookups, including ComponentBase's.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "introspection.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "component.hpp"
#include "component_info.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace keel {

namespace detail {

class Registry {
public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    // position: the component's place in the App's init order (of every component that may exist).
    template <class C>
    void add(C& component, std::size_t position) {
        ComponentBase& base = component;
        base.registry_ = this;
        base.needs_ = Needs<C>::table;
        base.name_ = typeName<C>();
        base.asyncInit_ = hasAsyncInit<C>;
        base.asyncStart_ = hasAsyncStart<C>;
        components_.push_back(&base);
        positions_.push_back(position);
    }
    // The most components the App can have; reserved up front.
    void reserve(std::size_t count) {
        components_.reserve(count);
        positions_.reserve(count);
        capacity_ = count;
    }

    // Called by init() once the components added so far are initialized: builds and adds the rest.
    void setLateStage(void (*build)(void*), void* context) noexcept {
        lateStage_ = build;
        lateContext_ = context;
    }

    // Only types some entry refers to get bindings; App::getComponent<T>() builds its own.
    void bind(TypeId id, Binding binding) { bindings_[id].push_back(binding); }

    // Set only when some component is async. ordered(k, m): the component at position k waits
    // for the one at position m (m < k), positions as given to add().
    void setOrdering(bool (*ordered)(std::size_t, std::size_t)) noexcept { ordered_ = ordered; }
    void disableAsync() {
        if (state_ != State::building) throw Error("keel: disableAsyncForDebugging() must be called before init()");
        async_ = false;
    }

    void init();
    void start();
    void stop() noexcept;
    void deinit() noexcept;

    bool initCalled() const noexcept { return state_ != State::building; }

    // user is empty for the composition root. Only built components are bound, so a choice's
    // options that weren't picked aren't found.
    const Binding* resolve(TypeId id, std::string_view dependency, std::string_view user, bool required) const {
        return resolve(findAll(id), dependency, user, required);
    }
    const Binding* resolve(std::span<const Binding> bindings, std::string_view dependency, std::string_view user,
                           bool required) const;

    const std::vector<Binding>& findAll(TypeId id) const {
        static const std::vector<Binding> none;
        auto it = bindings_.find(id);
        return it == bindings_.end() ? none : it->second;
    }

    std::span<const Timing> timings() const noexcept { return timings_; }

private:
    // stopped vs initialized: same component states, but a stopped app can't be started again.
    // initializing and starting: while init() or start() runs (a lookup may come from a hook).
    enum class State { building, initializing, initialized, starting, started, stopped, failed, deinitialized };

    class Schedule;

    [[noreturn]] void resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const;

    // From the component at index begin on. Throws after every thread has finished; the caller rolls back.
    void runPhase(Phase phase, std::size_t begin);
    void runOne(Phase phase, std::size_t i);
    bool runsAsync(Phase phase, std::size_t i) const noexcept;
    bool ordered(std::size_t k, std::size_t m) const noexcept { return ordered_(positions_[k], positions_[m]); }

    bool (*ordered_)(std::size_t, std::size_t) = nullptr;  // null: no component is async
    bool async_ = true;      // App::disableAsyncForDebugging()
    void (*lateStage_)(void*) = nullptr;  // null: every component is added before init()
    void* lateContext_ = nullptr;
    std::size_t capacity_ = 0;

    void stopAll() noexcept;
    void deinitAll() noexcept;

    // init() reserves room for every call an App can make, so recording never allocates,
    // also in the noexcept stop() and deinit().
    template <class Hook>
    void timed(Phase phase, ComponentBase& c, Hook hook) {
        const auto begin = std::chrono::steady_clock::now();
        try {
            (c.*hook)();
        } catch (...) {
            record(phase, c, begin, true);
            throw;  // unchanged
        }
        record(phase, c, begin, false);
    }
    // May run on several threads at once; appends under timingsMutex_.
    void record(Phase phase, const ComponentBase& c, std::chrono::steady_clock::time_point begin,
                bool failed) noexcept {
        const auto duration = std::chrono::steady_clock::now() - begin;
        const std::lock_guard lock(timingsMutex_);
        // Can't be full: at most 4 calls per component (init, start, stop, deinit; see timed()).
        // Checked since an allocating push_back could throw in noexcept code.
        assert(timings_.size() < timings_.capacity());
        if (timings_.size() == timings_.capacity()) return;
        timings_.push_back(
            Timing{c.name_, phase, std::chrono::duration_cast<std::chrono::nanoseconds>(duration), failed});
    }

    // Built by the App's constructor, then only read (also by several threads at once).
    std::vector<ComponentBase*> components_;  // in init order
    std::vector<std::size_t> positions_;      // of each, in the App's init order
    std::unordered_map<TypeId, std::vector<Binding>> bindings_;  // each in init order

    std::mutex timingsMutex_;
    std::vector<Timing> timings_;  // in the order the calls finished

    // Written only by the driving thread, never while a phase's threads run. Atomic for lookups
    // from threads the components start themselves.
    std::atomic<State> state_ = State::building;
};

// The caller's own lifecycle is checked first, so a misplaced lookup fails whether or not an
// optional dependency happens to be composed.
inline void ComponentBase::checkCanUse(std::string_view accessor, std::string_view dependency) const {
    if (registry_ == nullptr) {
        throw Error(concat({"keel: ", accessor, "<", dependency,
                            ">() called before the component was part of an application (from its constructor?). "
                            "Dependencies are available from init() on."}));
    }
    if (!registry_->initCalled()) throw Error(concat({"keel: ", name_, " used ", dependency, " before init()"}));
    if (state_ == State::deinitialized) {
        throw Error(concat({"keel: ", name_, " used ", dependency, " after its deinit()"}));
    }
}

inline void* ComponentBase::lookup(TypeId id, std::string_view dependency, bool required) const {
    checkCanUse(required ? "getComponent" : "findComponent", dependency);
    const Binding* b = registry_->resolve(id, dependency, name_, required);
    return b == nullptr ? nullptr : use(*b, dependency);
}

inline const std::vector<Binding>& ComponentBase::lookupAll(TypeId id, std::string_view dependency) const {
    checkCanUse("getAll", dependency);
    return registry_->findAll(id);
}

// The dependencies are initialized by now, async too (see Registry::Schedule).
inline void ComponentBase::checkDependencies() const {
    for (const Need& need : needs_) lookup(need.id, need.name(), need.use == Use::required);
}

inline void* ComponentBase::use(const Binding& b, std::string_view dependency) const {
    const State state = b.owner->state_;
    if (state == State::initialized || state == State::started) return b.object;
    if (state == State::created) {
        throw Error(concat({"keel: ", name_, " used ", dependency, " before it was initialized"}));
    }
    throw Error(concat({"keel: ", name_, " used ", dependency, " after it was deinitialized"}));
}

inline const Binding* Registry::resolve(std::span<const Binding> bindings, std::string_view dependency,
                                        std::string_view user, bool required) const {
    if (bindings.size() == 1) return &bindings.front();
    if (bindings.empty() && !required) return nullptr;
    resolveFailed(bindings, dependency, user);
}

// Checked at compile time; reached only by the composition root, which may look up a
// component of a choice's option that wasn't picked.
inline void Registry::resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const {
    const std::string who = user.empty() ? concat({"keel: getComponent<", dependency, ">()"})
                                         : concat({"keel: ", user, " uses ", dependency});
    if (bindings.empty()) throw Error(concat({who, ", which is not part of the application"}));
    std::string names;
    for (const Binding& b : bindings) names += concat({names.empty() ? "" : ", ", b.owner->name_});
    throw Error(concat({who, ": several providers are built: ", names}));
}

}  // namespace detail

}  // namespace keel
