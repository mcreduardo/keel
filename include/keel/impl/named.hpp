// keel::named<T, "name">: several instances of one class, each its own type. A utility built on the
// public declarations only; the framework doesn't depend on it.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <type_traits>

namespace keel {

/// A string usable as a template argument: keel::named<Uart, "gps">.
template <std::size_t N>
struct fixed_string {
    char text[N]{};
    constexpr fixed_string(const char (&s)[N]) noexcept { std::copy_n(s, N, text); }
    constexpr std::string_view view() const noexcept { return {text, N - 1}; }
};

namespace detail {
template <class T>
struct NamedDependencies {
    using type = uses<>;
};
template <class T>
    requires requires { typename T::dependencies; }
struct NamedDependencies<T> {
    using type = typename T::dependencies;
};
}  // namespace detail

/// A distinct type per instance of T. T declares its dependencies and has a constructor
/// `T(dependencies d, std::string_view instance)`; without it, keel reports ConstructorMismatch.
template <class T, fixed_string Name>
class named : public T {
public:
    static constexpr std::string_view instance = Name.view();
    using dependencies = typename detail::NamedDependencies<T>::type;
    explicit named(dependencies d)
        requires std::is_constructible_v<T, dependencies, std::string_view>
        : T(d, instance) {}
};

}  // namespace keel
