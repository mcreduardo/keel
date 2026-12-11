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

// What one phase runs: steps 0..size()-1, in init order. Step i waits for the earlier steps j
// with waitsFor(i, j); an async step runs on a thread of its own.
struct Steps {
    virtual std::size_t size() const noexcept = 0;
    virtual bool async(std::size_t i) const noexcept = 0;
    virtual bool waitsFor(std::size_t i, std::size_t j) const noexcept = 0;
    virtual std::string_view name(std::size_t i) const noexcept = 0;
    virtual void run(std::size_t i) = 0;  // may throw

protected:
    ~Steps() = default;
};

class Registry {
public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    // count: every component the App can have, options included. Called first.
    void reserve(std::size_t count) {
        components_.assign(count, nullptr);
        timings_.reserve(4 * count);  // see record()
    }
    // Before any component is constructed, so that the map is only read while they are.
    void bind(TypeId id, Binding binding) { bindings_[id].push_back(binding); }
    // Once constructed. position: in the App's init order.
    void add(ComponentBase& component, std::size_t position) noexcept {
        component.state_ = ComponentBase::State::ready;
        components_[position] = &component;
    }
    // Just before it is destroyed.
    void remove(std::size_t position) noexcept { components_[position] = nullptr; }

    // Set only when some component is async: ordered(k, m) is whether the component at
    // position k waits for the one at position m (m < k).
    void setOrdering(bool (*ordered)(std::size_t, std::size_t)) noexcept { ordered_ = ordered; }
    void disableAsync() noexcept { async_ = false; }
    bool ordered(std::size_t k, std::size_t m) const noexcept { return ordered_(k, m); }
    bool anyAsync() const noexcept { return ordered_ != nullptr && async_; }

    // Throws after every thread has finished; the caller rolls back.
    void runSteps(Phase phase, Steps& steps);
    // Before ~Steps, so the components' lookups pass the checks.
    void constructed() noexcept { state_ = State::ready; }

    void start();
    void stop() noexcept;

    // user is empty for the composition root. Providers not built (options not picked) are skipped.
    const Binding* resolve(TypeId id, std::string_view dependency, std::string_view user, bool required) const {
        return resolve(findAll(id), dependency, user, required);
    }
    const Binding* resolve(std::span<const Binding> bindings, std::string_view dependency, std::string_view user,
                           bool required) const;
    // Before constructing user: catches a lookup of its constructor that would still fail.
    void checkNeeds(std::span<const Need> needs, std::string_view user) const {
        for (const Need& need : needs) resolve(need.id, need.name(), user, need.use == Use::required);
    }

    const std::vector<Binding>& findAll(TypeId id) const {
        static const std::vector<Binding> none;
        auto it = bindings_.find(id);
        return it == bindings_.end() ? none : it->second;
    }
    ComponentBase* at(std::size_t position) const noexcept { return components_[position]; }

    std::span<const Timing> timings() const noexcept { return timings_; }

    // May run on several threads at once; appends under timingsMutex_. reserve() made room for
    // every call an App can make (4 per component), so this never allocates, also in noexcept code.
    void record(Phase phase, std::string_view name, std::chrono::steady_clock::time_point begin,
                bool failed) noexcept {
        const auto duration = std::chrono::steady_clock::now() - begin;
        const std::lock_guard lock(timingsMutex_);
        assert(timings_.size() < timings_.capacity());
        if (timings_.size() == timings_.capacity()) return;
        timings_.push_back(
            Timing{name, phase, std::chrono::duration_cast<std::chrono::nanoseconds>(duration), failed});
    }

private:
    // stopped vs ready: same component states, but a stopped app can't be started again.
    enum class State { constructing, ready, starting, started, stopped, failed };

    class Schedule;
    class StartSteps;

    [[noreturn]] void resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const;

    void startOne(ComponentBase& c);
    static bool startsAsync(const ComponentBase& c) noexcept { return c.asyncStart_; }
    void stopAll() noexcept;

    bool (*ordered_)(std::size_t, std::size_t) = nullptr;  // null: no component is async
    bool async_ = true;  // keel::disableAsyncForDebugging

    // Written by the App's constructor (a component's slot by the thread constructing it), then
    // only read, also by several threads at once.
    std::vector<ComponentBase*> components_;  // by position in init order; null if not built
    std::unordered_map<TypeId, std::vector<Binding>> bindings_;  // each in init order

    std::mutex timingsMutex_;
    std::vector<Timing> timings_;  // in the order the calls finished

    // Written only by the driving thread, never while a phase's threads run. Atomic for lookups
    // from threads the components start themselves.
    std::atomic<State> state_ = State::constructing;
};

// The caller's own state is checked first, so a misplaced lookup fails whether or not an
// optional dependency happens to be composed.
inline void ComponentBase::checkCanUse(std::string_view accessor, std::string_view dependency) const {
    if (registry_ == nullptr) {
        throw Error(concat({"keel: ", accessor, "<", dependency,
                            ">() called on a component that an App didn't construct"}));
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

// The dependencies are constructed by now, async too (see Registry::Schedule).
inline void* ComponentBase::use(const Binding& b, std::string_view dependency) const {
    ComponentBase* owner = registry_->at(b.position);
    if (owner == nullptr) return nullptr;
    if (owner->state_ == State::constructing) {
        throw Error(concat({"keel: ", name_, " used ", dependency, " before it was constructed"}));
    }
    return b.object(*owner);
}

inline const Binding* Registry::resolve(std::span<const Binding> bindings, std::string_view dependency,
                                        std::string_view user, bool required) const {
    const Binding* found = nullptr;
    std::size_t built = 0;
    for (const Binding& b : bindings) {
        if (components_[b.position] == nullptr) continue;
        found = &b;
        ++built;
    }
    if (built == 1) return found;
    if (built == 0 && !required) return nullptr;
    resolveFailed(bindings, dependency, user);
}

// Checked at compile time; reached only for a component of a choice's option that wasn't picked.
inline void Registry::resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const {
    const std::string who = user.empty() ? concat({"keel: getComponent<", dependency, ">()"})
                                         : concat({"keel: ", user, " uses ", dependency});
    std::string names;
    for (const Binding& b : bindings) {
        if (const ComponentBase* c = components_[b.position]) names += concat({names.empty() ? "" : ", ", c->name_});
    }
    if (names.empty()) throw Error(concat({who, ", which is not part of the application"}));
    throw Error(concat({who, ": several providers are built: ", names}));
}

}  // namespace detail

}  // namespace keel
