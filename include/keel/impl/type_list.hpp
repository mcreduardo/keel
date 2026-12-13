// Type lists and other type-level helpers.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <cstddef>
#include <initializer_list>
#include <tuple>
#include <type_traits>
#include <utility>

namespace keel {

namespace detail {

template <class... Ts>
struct TypeList {};

// Loops, not fold expressions: Clang caps a fold at 256 operands.
constexpr bool anyOf(std::initializer_list<bool> values) noexcept {
    for (bool v : values) {
        if (v) return true;
    }
    return false;
}
constexpr std::size_t countTrue(std::initializer_list<bool> values) noexcept {
    std::size_t n = 0;
    for (bool v : values) n += v ? 1 : 0;
    return n;
}

template <class T, class List>
struct ContainsImpl;
template <class T, class... Ts>
struct ContainsImpl<T, TypeList<Ts...>> : std::bool_constant<anyOf({std::is_same_v<T, Ts>...})> {};
template <class T, class List>
inline constexpr bool contains = ContainsImpl<T, List>::value;

template <class T, class List>
struct CountIn;
template <class T, class... Ts>
struct CountIn<T, TypeList<Ts...>> {
    static constexpr std::size_t value = countTrue({std::is_same_v<T, Ts>...});
};
template <class List>
struct UniqueList;
template <class... Ts>
struct UniqueList<TypeList<Ts...>>
    : std::bool_constant<countTrue({(CountIn<Ts, TypeList<Ts...>>::value > 1)...}) == 0> {};

template <class... Lists>
struct ConcatImpl {
    using type = TypeList<>;
};
template <class... As>
struct ConcatImpl<TypeList<As...>> {
    using type = TypeList<As...>;
};
template <class... As, class... Bs, class... Rest>
struct ConcatImpl<TypeList<As...>, TypeList<Bs...>, Rest...> : ConcatImpl<TypeList<As..., Bs...>, Rest...> {};
template <class... Lists>
using Concat = typename ConcatImpl<Lists...>::type;

template <class T>
inline constexpr bool alwaysFalse = false;

template <class List, class T>
struct AppendImpl;
template <class... Ts, class T>
struct AppendImpl<TypeList<Ts...>, T> {
    using type = TypeList<Ts..., T>;
};
template <class List, class T>
using Append = typename AppendImpl<List, T>::type;

// The first type of a TypeList, or Fallback if it is empty.
template <class List, class Fallback>
struct FirstOrImpl {
    using type = Fallback;
};
template <class T, class... Ts, class Fallback>
struct FirstOrImpl<TypeList<T, Ts...>, Fallback> {
    using type = T;
};
template <class List, class Fallback>
using FirstOr = typename FirstOrImpl<List, Fallback>::type;

// `R C::*` also matches `R (C::*)(Args...)`, with R deduced as the function type.
template <class M>
struct MemberOf;
template <class R, class C>
struct MemberOf<R C::*> {
    using type = C;
};

// Class templates at namespace scope, not members of Composition: MSVC doesn't expand a pack
// inside a member function's return type there.
template <class List, auto Keep, class Sequence>
struct KeepIf;
template <class... Ts, auto Keep, std::size_t... Is>
struct KeepIf<TypeList<Ts...>, Keep, std::index_sequence<Is...>> {
    using type = Concat<std::conditional_t<Keep[Is], TypeList<Ts>, TypeList<>>...>;
};

template <class List, auto Index, class Sequence>
struct Reorder;
template <class... Ts, auto Index, std::size_t... Is>
struct Reorder<TypeList<Ts...>, Index, std::index_sequence<Is...>> {
    using type = TypeList<std::tuple_element_t<Index[Is], std::tuple<Ts...>>...>;
};

// A class whose operator() is a single non-template function (not a generic lambda).
template <class F>
inline constexpr bool hasPlainCallOperator = requires { &F::operator(); };

}  // namespace detail

}  // namespace keel
