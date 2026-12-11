// The vocabulary for declaring components: Error, markers, Bundle, base classes. See docs/dependencies.md.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <stdexcept>

namespace keel {

/// Composition and usage errors reported at runtime.
class Error : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// Optional dependency: findComponent<T>() returns it, or nullptr if absent (or in an option not picked).
template <class T>
struct Optional {};

/// Ordering-only dependency: init after T if composed; After<All<I>>: after every provider of I. No access.
template <class T>
struct After {};

/// Base class: this component implements the interface I (derive from I publicly too).
template <class I>
struct Provides;  // defined in lists.hpp because of physical design limitations

/// Dependency on every provider of the interface I, in init order.
template <class I>
struct All {};

/// Base class that constructs (initializes) this component on a thread of its own.
struct AsyncInit {};

/// Base class that runs this component's start() on a thread of its own.
struct AsyncStart {};

/// A named group of components, listed in compose<...> or App<...> in place of them.
template <class... Components>
struct Bundle {};

/// Listed in App<...>: components constructed before any keel::Choice is made.
template <class... Components>
struct Boot {};

/// The empty option of a keel::Choice: nothing is built.
struct None {};

/// Base class of a decision made once the keel::Boot<...> components are constructed. Exactly one
/// option (a component, a keel::Bundle<...> or keel::None) is built. The derived class defines
/// `static Pick choose(const T&...)`, each T a component of keel::Boot<...>.
template <class... Options>
struct Choice;  // defined in lists.hpp because of physical design limitations

/// The type of keel::disableAsyncForDebugging.
struct DisableAsync {};
/// First argument of an App's constructor: every component runs on the calling thread, in init order.
inline constexpr DisableAsync disableAsyncForDebugging{};

}  // namespace keel
