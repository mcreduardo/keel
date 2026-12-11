// keel::Component<...>, the base class of every component: accessors and lifecycle hooks.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "diagnostics.hpp"

#include <atomic>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace keel {

// Forward-declared for ComponentBase's friend declaration.
template <class... Dependencies>
class Component;

namespace detail {

class Registry;
class ComponentBase;

// What a lookup finds: a provider by its position in the App's init order, and how to reach
// the bound type from it. Defined before keel::Component<...>, whose getAll<I>() reads it.
struct Binding {
    std::size_t position;
    void* (*object)(ComponentBase&);  // the component, or its interface subobject
};

// Defined in diagnostics.hpp; keel::Component<...>'s constructor instantiates it.
template <class Base>
struct ComponentListCheck;

// Set by the App on the thread that constructs a component; ComponentBase() takes it.
struct Joining {
    Registry* registry;
    std::string_view name;
    bool asyncStart;
};
inline thread_local const Joining* joining = nullptr;

class ComponentBase {
public:
    ComponentBase() noexcept {
        if (joining == nullptr) return;  // not constructed by an App
        registry_ = joining->registry;
        name_ = joining->name;
        asyncStart_ = joining->asyncStart;
        joining = nullptr;  // for this component only, not for components it constructs
    }
    ComponentBase(const ComponentBase&) = delete;
    ComponentBase& operator=(const ComponentBase&) = delete;
    virtual ~ComponentBase() = default;

    /// The component's type name; empty if it wasn't constructed by an App.
    std::string_view componentName() const noexcept { return name_; }

protected:
    /// Begin activity; runs after every component is constructed. May throw.
    virtual void start() {}
    /// End activity; runs in reverse order, before any component is destroyed.
    virtual void stop() noexcept {}

private:
    friend class Registry;
    template <class...>
    friend class keel::Component;

    // A stopped component is ready again.
    enum class State : unsigned char { constructing, ready, started };

    void* lookup(TypeId id, std::string_view dependency, bool required) const;
    // Every component bound to id, in init order; pass each one to use(), which skips those not built.
    const std::vector<Binding>& lookupAll(TypeId id, std::string_view dependency) const;
    void checkCanUse(std::string_view accessor, std::string_view dependency) const;
    // nullptr if the provider isn't built (an option not picked).
    void* use(const Binding& binding, std::string_view dependency) const;

    Registry* registry_ = nullptr;
    std::string_view name_;
    bool asyncStart_ = false;

    // Written only by the thread running this component's step; ordered by Registry::Schedule.
    // Atomic so a lookup from a thread the component started itself isn't a data race.
    std::atomic<State> state_ = State::constructing;
};

}  // namespace detail

/// Base class of every component; lists its dependencies (see docs/dependencies.md).
template <class... Dependencies>
class Component : public detail::ComponentBase {
public:
    using Entries = detail::TypeList<Dependencies...>;  // as written
    using RequiredDependencies = detail::TargetsOf<Entries, detail::Use::required>;
    using OptionalDependencies = detail::TargetsOf<Entries, detail::Use::optional>;
    using AfterDependencies = detail::TargetsOf<Entries, detail::Use::ordering>;
    using AllDependencies = detail::TargetsOf<Entries, detail::Use::all, detail::Use::optionalAll>;
    using AfterAllDependencies = detail::TargetsOf<Entries, detail::Use::orderingAll>;
    // Only valid entries: an invalid one is InvalidDependency, even if listed twice.
    using DeclaredDependencies = detail::ValidTargets<Dependencies...>;

    // T, Optional<T>, After<T>, All<T>, Optional<All<T>> and After<All<T>> all name T: two are a duplicate.
    static constexpr bool uniqueEntries = detail::UniqueList<DeclaredDependencies>::value;

private:
    // Accessor asserts are skipped for a T the list itself is wrong about: one mistake, one error.
    template <class T>
    static constexpr bool checkedAccess = !detail::listMistakeOn<T, Dependencies...>;
    template <class T>
    static constexpr bool baseMarker = detail::isMarker<T> && detail::Split<T>::use == detail::Use::required;

public:
    // Checked here, not in the class body: a failed check there would make every later use an error.
    Component() noexcept { static_assert(sizeof(detail::ComponentListCheck<Component>) > 0); }

protected:
    /// A required dependency, usable from the constructor on (member initializers included).
    template <class T>
    T& getComponent() const {
        if constexpr (baseMarker<T> && checkedAccess<T>) {
            static_assert(!baseMarker<T>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<T>) {
            static_assert(!detail::contains<T, OptionalDependencies>,
                          "keel: T is declared keel::Optional<T>; use findComponent<T>(), which may return nullptr");
            static_assert(!detail::contains<T, AfterDependencies>,
                          "keel: T is declared keel::After<T>, which is ordering only; replace it with T to use T");
            static_assert(!detail::contains<T, AllDependencies>,
                          "keel: T is declared keel::All<T> or keel::Optional<keel::All<T>>; use getAll<T>()");
            static_assert(!detail::contains<T, AfterAllDependencies>,
                          "keel: T is declared keel::After<keel::All<T>>, which is ordering only; replace it with "
                          "keel::All<T> (or keel::Optional<keel::All<T>>) and use getAll<T>()");
            static_assert(detail::contains<T, DeclaredDependencies>,
                          "keel: getComponent<T>() requires T to be listed in this component's keel::Component<...>");
        }
        return *static_cast<T*>(lookup(detail::typeId<T>(), detail::typeName<T>(), true));
    }

    /// An optional dependency, or nullptr if not composed (or in an option not picked).
    template <class T>
    T* findComponent() const {
        if constexpr (baseMarker<T> && checkedAccess<T>) {
            static_assert(!baseMarker<T>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<T>) {
            static_assert(!detail::contains<T, RequiredDependencies>,
                          "keel: T is a required dependency; use getComponent<T>(), which never returns nullptr");
            static_assert(!detail::contains<T, AfterDependencies>,
                          "keel: T is declared keel::After<T>, which is ordering only; replace it with "
                          "keel::Optional<T> to use T");
            static_assert(!detail::contains<T, AllDependencies>,
                          "keel: T is declared keel::All<T> or keel::Optional<keel::All<T>>; use getAll<T>()");
            static_assert(!detail::contains<T, AfterAllDependencies>,
                          "keel: T is declared keel::After<keel::All<T>>, which is ordering only; replace it with "
                          "keel::All<T> (or keel::Optional<keel::All<T>>) and use getAll<T>()");
            static_assert(detail::contains<T, DeclaredDependencies>,
                          "keel: findComponent<T>() requires keel::Optional<T> in this component's "
                          "keel::Component<...>");
        }
        return static_cast<T*>(lookup(detail::typeId<T>(), detail::typeName<T>(), false));
    }

    /// Every provider of I, in init order (of the options, only those picked).
    template <class I>
    std::vector<I*> getAll() const {
        if constexpr (baseMarker<I> && checkedAccess<I>) {
            static_assert(!baseMarker<I>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<I>) {
            static_assert(!detail::contains<I, RequiredDependencies>,
                          "keel: I is a required dependency (one provider); use getComponent<I>(), or replace it "
                          "with keel::All<I> to use every provider");
            static_assert(!detail::contains<I, OptionalDependencies>,
                          "keel: I is declared keel::Optional<I> (at most one provider); use findComponent<I>(), or "
                          "replace it with keel::Optional<keel::All<I>> to use every provider");
            static_assert(!detail::contains<I, AfterDependencies>,
                          "keel: I is declared keel::After<I>, which is ordering only; replace it with "
                          "keel::All<I> (or keel::Optional<keel::All<I>>) to use I");
            static_assert(!detail::contains<I, AfterAllDependencies>,
                          "keel: I is declared keel::After<keel::All<I>>, which is ordering only; replace it with "
                          "keel::All<I> (or keel::Optional<keel::All<I>>) to use I");
            static_assert(detail::contains<I, DeclaredDependencies>,
                          "keel: getAll<I>() requires keel::All<I> or keel::Optional<keel::All<I>> in this "
                          "component's keel::Component<...>");
        }
        constexpr std::string_view name = detail::typeName<I>();
        const std::vector<detail::Binding>& bindings = lookupAll(detail::typeId<I>(), name);
        std::vector<I*> out;
        out.reserve(bindings.size());  // the one allocation, if any provider may exist
        for (const detail::Binding& b : bindings) {
            if (void* object = use(b, name)) out.push_back(static_cast<I*>(object));
        }
        return out;
    }
};

}  // namespace keel
