// What keel reads from a component type: its declarations, as one list of entries, and traits.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "lists.hpp"
#include "declarations.hpp"

#include <type_traits>

namespace keel {

namespace detail {

// A class template, so that each C is read once.
template <class C>
struct ComponentInfo {
    using UsesDeclaration = typename decltype(usesDeclarationOf<C>())::type;
    using OrderingDeclaration = typename decltype(orderingDeclarationOf<C>())::type;
    using ProvidesDeclaration = typename decltype(providesDeclarationOf<C>())::type;
    using LifecycleDeclaration = typename decltype(lifecycleDeclarationOf<C>())::type;

    using Uses = typename EntriesOfDeclaration<uses, UsesDeclaration>::type;  // as written
    using Entries = Concat<Uses, typename AsOrdering<typename EntriesOfDeclaration<after, OrderingDeclaration>::type>::type>;
    using Provides = typename EntriesOfDeclaration<implements, ProvidesDeclaration>::type;
    using Stages = typename EntriesOfDeclaration<stages, LifecycleDeclaration>::type;

    // Only valid entries: an invalid one is InvalidDependency, even if listed twice.
    using Declared = typename ValidTargetsOf<Entries>::type;
    // T, optional<T>, after<T>, all<T>, optional<all<T>> and after<all<T>> all name T: two are a duplicate.
    static constexpr bool uniqueEntries = UniqueList<Declared>::value;

    // Written for keel: declares something itself (a nested alias).
    static constexpr bool nestedDependencies = requires { typename C::dependencies; };
    static constexpr bool writtenForKeel =
        nestedDependencies || requires { typename C::ordering; } || requires { typename C::provides; };
    static constexpr bool nestedLifecycle = requires { typename C::lifecycle; };
};
template <class C>
using EntriesOf = typename ComponentInfo<C>::Entries;
template <class C>
using UsesOf = typename ComponentInfo<C>::Uses;
template <class C>
using ProvidesOf = typename ComponentInfo<C>::Provides;
template <class C>
using StagesOf = typename ComponentInfo<C>::Stages;
template <class C>
inline constexpr bool uniqueEntriesOf = ComponentInfo<C>::uniqueEntries;

// The pointer conversion checks access and ambiguity, and is false for an incomplete I.
template <class C, class I>
constexpr bool convertsTo() {
    if constexpr (couldBeComponent<I>) {
        return std::is_convertible_v<C*, I*>;
    } else {
        return false;
    }
}

// A complete class type keel can hold (not one of keel's markers).
template <class T>
constexpr bool isComponentTypeImpl() {
    if constexpr (couldBeComponent<T> && !isBundle<T>) {
        return requires { sizeof(T); };
    } else {
        return false;
    }
}
template <class T>
inline constexpr bool isComponentType = isComponentTypeImpl<T>();

// A declaration C has but keel can't read (private or protected, the default in a class): in a
// class deriving from C and from one that declares all four, the name is ambiguous.
struct DeclaresAll {
    using dependencies = void;
    using ordering = void;
    using provides = void;
    using lifecycle = void;
};
template <class C>
struct Probe : C, DeclaresAll {};
template <class C>
constexpr bool hiddenDeclarationImpl() {
    if constexpr (std::is_class_v<C> && !std::is_final_v<C>) {
        return (!requires { typename Probe<C>::dependencies; } && !requires { typename C::dependencies; }) ||
               (!requires { typename Probe<C>::ordering; } && !requires { typename C::ordering; }) ||
               (!requires { typename Probe<C>::provides; } && !requires { typename C::provides; }) ||
               (!requires { typename Probe<C>::lifecycle; } && !requires { typename C::lifecycle; });
    } else {
        return false;
    }
}
template <class C>
inline constexpr bool hiddenDeclaration = hiddenDeclarationImpl<C>();

// How keel constructs C.
enum class Construction : unsigned char { fromDependencies, fromValues, byDefault };
template <class C>
inline constexpr Construction constructionOf =
    ComponentInfo<C>::nestedDependencies
        ? Construction::fromDependencies
        : (std::is_same_v<UsesOf<C>, TypeList<>> ? Construction::byDefault : Construction::fromValues);

template <class C, class Uses>
struct ConstructibleImpl;
template <class C, class... Es>
struct ConstructibleImpl<C, TypeList<Es...>> {
    static constexpr bool value = [] {
        if constexpr (constructionOf<C> == Construction::fromDependencies) {
            return std::is_constructible_v<C, uses<Es...>>;
        } else if constexpr (constructionOf<C> == Construction::fromValues) {
            return std::is_constructible_v<C, Handed<Es>...>;
        } else {
            return std::is_default_constructible_v<C>;
        }
    }();
};
template <class C>
inline constexpr bool constructible = ConstructibleImpl<C, UsesOf<C>>::value;

template <class Uses>
inline constexpr bool orderingInUses = false;
template <class... Es>
inline constexpr bool orderingInUses<TypeList<Es...>> = (isSpecializationOf<Es, after> || ...);

template <class C>
inline constexpr bool declarationsWellFormed = !orderingInUses<UsesOf<C>> &&
    !std::is_same_v<typename ComponentInfo<C>::UsesDeclaration, Wrong<uses>> &&
    !std::is_same_v<typename ComponentInfo<C>::OrderingDeclaration, Wrong<after>> &&
    !std::is_same_v<typename ComponentInfo<C>::ProvidesDeclaration, Wrong<implements>> &&
    !std::is_same_v<typename ComponentInfo<C>::LifecycleDeclaration, Wrong<stages>>;

// The first interface C lists in keel::implements<...> without deriving from it publicly, else void.
template <class C, class Provided>
struct FirstNotDerivedImpl;
template <class C, class... Is>
struct FirstNotDerivedImpl<C, TypeList<Is...>> {
    using type = FirstOr<Concat<TypeList<>, std::conditional_t<convertsTo<C, Is>(), TypeList<>, TypeList<Is>>...>, void>;
};
template <class C>
using FirstNotDerived = typename FirstNotDerivedImpl<C, ProvidesOf<C>>::type;

template <class C>
constexpr bool componentImpl() {
    if constexpr (isComponentType<C>) {
        return !std::is_abstract_v<C> && !hiddenDeclaration<C> && std::is_nothrow_destructible_v<C> &&
               declarationsWellFormed<C> &&
               std::is_void_v<FirstNotDerived<C>> && constructible<C>;
    } else {
        return false;
    }
}

}  // namespace detail

/// A class keel can construct on its own terms: declarations of the right kinds, deriving from what
/// it implements, a constructor matching its dependencies, a noexcept destructor. Whether its dependencies exist is the composition's check.
template <class C>
concept component = detail::componentImpl<C>();

}  // namespace keel
