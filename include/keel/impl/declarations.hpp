// keel::uses<...>, the dependencies a constructor receives, and the traits keel reads from a class.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "lists.hpp"

#include <cstddef>
#include <span>
#include <tuple>
#include <type_traits>

namespace keel {

namespace detail {

// What an entry of keel::uses<...> is handed over as.
template <class E>
struct HandedImpl {
    using type = E&;
};
template <class T>
struct HandedImpl<optional<T>> {
    using type = T*;
};
template <class I>
struct HandedImpl<all<I>> {
    using type = std::span<I* const>;
};
template <class I>
struct HandedImpl<optional<all<I>>> {
    using type = std::span<I* const>;
};
template <class E>
using Handed = typename HandedImpl<E>::type;

template <class T, class... Es>
inline constexpr bool declaresRequired = ((std::is_same_v<Es, T>) || ...);
template <class T, class... Es>
inline constexpr bool declaresOptional = ((std::is_same_v<Es, optional<T>>) || ...);
// Only after a static_assert has failed: never called.
template <class T>
T* unreachable() noexcept {
    return nullptr;
}

template <class I, class... Es>
inline constexpr bool declaresAll = ((std::is_same_v<Es, all<I>> || std::is_same_v<Es, optional<all<I>>>) || ...);

}  // namespace detail

/// `using dependencies = keel::uses<...>;` and the constructor `C(dependencies d)`: the declaration
/// is the parameter. Entries: T, keel::optional<T>, keel::all<I>, keel::optional<keel::all<I>>.
template <class... Entries>
class uses {
public:
    /// From each entry's value, in order: T&, T* (optional), std::span<I* const> (all). Tests pass fakes.
    uses(detail::Handed<Entries>... entries) noexcept : entries_(entries...) {}

    /// A required dependency.
    template <class T>
    T& get() const noexcept {
        if constexpr (detail::declaresRequired<T, Entries...>) {
            return std::get<detail::indexIn<T, Entries...>>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<T, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresOptional<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::optional<T>; use find<T>(), which may return nullptr");
            } else if constexpr (detail::declaresAll<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::all<T> (or keel::optional<keel::all<T>>); use all<T>()");
            } else {
                static_assert(detail::alwaysFalse<T>, "keel: get<T>() requires T in this class's keel::uses<...>");
            }
            return *detail::unreachable<T>();
        }
    }

    /// An optional dependency, or nullptr if it isn't built.
    template <class T>
    T* find() const noexcept {
        if constexpr (detail::declaresOptional<T, Entries...>) {
            return std::get<detail::indexIn<optional<T>, Entries...>>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<T, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresRequired<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is a required dependency; use get<T>(), which never returns nullptr");
            } else if constexpr (detail::declaresAll<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::all<T> (or keel::optional<keel::all<T>>); use all<T>()");
            } else {
                static_assert(detail::alwaysFalse<T>,
                              "keel: find<T>() requires keel::optional<T> in this class's keel::uses<...>");
            }
            return nullptr;
        }
    }

    /// Every provider of I that is built, in construction order.
    template <class I>
    std::span<I* const> all() const noexcept {
        if constexpr (detail::declaresAll<I, Entries...>) {
            return std::get<allIndex<I>()>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<I, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresRequired<I, Entries...>) {
                static_assert(detail::alwaysFalse<I>,
                              "keel: I is a required dependency (one provider); use get<I>(), or declare keel::all<I>");
            } else if constexpr (detail::declaresOptional<I, Entries...>) {
                static_assert(detail::alwaysFalse<I>,
                              "keel: I is declared keel::optional<I> (at most one provider); use find<I>(), or "
                              "declare keel::optional<keel::all<I>>");
            } else {
                static_assert(detail::alwaysFalse<I>,
                              "keel: all<I>() requires keel::all<I> or keel::optional<keel::all<I>> in this class's "
                              "keel::uses<...>");
            }
            return {};
        }
    }

private:
    template <class I>
    static constexpr std::size_t allIndex() noexcept {
        constexpr bool match[] = {false, (std::is_same_v<Entries, keel::all<I>> ||
                                          std::is_same_v<Entries, optional<keel::all<I>>>)...};
        std::size_t i = 0;
        while (i < sizeof...(Entries) && !match[i + 1]) ++i;
        return i;
    }

    std::tuple<detail::Handed<Entries>...> entries_;
};

/// The dependencies keel reads for C: C::dependencies, or a specialization deriving from keel::uses<...>
/// for a class that isn't written for keel (it is then constructed from the entries' values).
template <class C>
struct dependencies : uses<> {};
/// The ordering-only dependencies: C::ordering, or a specialization deriving from keel::after<...>.
template <class C>
struct ordering : after<> {};
/// The interfaces C provides: C::provides, or a specialization deriving from keel::implements<...>.
template <class C>
struct provides : implements<> {};
/// The stages C takes part in: C::lifecycle, or a specialization deriving from keel::stages<...>.
template <class C>
struct lifecycle : stages<> {};

namespace detail {

// A declaration of the wrong kind reads as Wrong<Expected>: the class lists nothing, and the
// mistake is reported once (WrongDeclaration).
template <template <class...> class Expected>
struct Wrong {};

template <template <class...> class K, class... Ts>
TypeList<Ts...> entriesOfBase(const K<Ts...>*);

// A nested alias must be K<...> itself.
template <template <class...> class K, class T>
constexpr auto declaredNestedAs() {
    if constexpr (isSpecializationOf<T, K>) {
        return std::type_identity<T>{};
    } else {
        return std::type_identity<Wrong<K>>{};
    }
}

template <template <class...> class K, class T>
constexpr auto declaredAs() {
    if constexpr (isSpecializationOf<T, K>) {
        return std::type_identity<T>{};
    } else if constexpr (requires { entriesOfBase<K>(static_cast<const T*>(nullptr)); }) {
        return std::type_identity<T>{};  // a specialization of the trait, deriving from K<...>
    } else {
        return std::type_identity<Wrong<K>>{};
    }
}

// Each declaration: the nested alias if the class has one, else the trait.
template <class C>
constexpr auto usesDeclarationOf() {
    if constexpr (requires { typename C::dependencies; }) {
        return declaredNestedAs<uses, typename C::dependencies>();
    } else {
        return declaredAs<uses, keel::dependencies<C>>();
    }
}
template <class C>
constexpr auto orderingDeclarationOf() {
    if constexpr (requires { typename C::ordering; }) {
        return declaredNestedAs<after, typename C::ordering>();
    } else {
        return declaredAs<after, keel::ordering<C>>();
    }
}
template <class C>
constexpr auto providesDeclarationOf() {
    if constexpr (requires { typename C::provides; }) {
        return declaredNestedAs<implements, typename C::provides>();
    } else {
        return declaredAs<implements, keel::provides<C>>();
    }
}
template <class C>
constexpr auto lifecycleDeclarationOf() {
    if constexpr (requires { typename C::lifecycle; }) {
        return declaredNestedAs<stages, typename C::lifecycle>();
    } else {
        return declaredAs<stages, keel::lifecycle<C>>();
    }
}

template <template <class...> class K, class D>
struct EntriesOfDeclaration {
    using type = decltype(entriesOfBase<K>(static_cast<const D*>(nullptr)));
};
template <template <class...> class K>
struct EntriesOfDeclaration<K, Wrong<K>> {
    using type = TypeList<>;
};

template <class List>
struct AsOrdering;
template <class... Es>
struct AsOrdering<TypeList<Es...>> {
    using type = TypeList<After<Es>...>;
};

}  // namespace detail

}  // namespace keel
