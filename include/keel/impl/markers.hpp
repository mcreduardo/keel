// The vocabulary for declaring components and compositions. See docs/dependencies.md.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <stdexcept>
#include <string_view>

namespace keel {

/// Usage errors reported at runtime.
class error : public std::logic_error {
public:
    using std::logic_error::logic_error;
};

/// In keel::uses<...>: a dependency that may be absent; find<T>() returns it or nullptr.
template <class T>
struct optional {};

/// In keel::uses<...>: every provider of the interface I, in construction order; all<I>() returns them.
template <class I>
struct all {};

/// `using ordering = keel::after<...>;`: constructed and staged after these, without using them.
/// Entries: T, or keel::all<I> (after every provider of I).
template <class... Entries>
struct after {};

/// `using provides = keel::implements<...>;`: the interfaces a component can be found by, besides
/// itself. The class must derive from each publicly.
template <class... Interfaces>
struct implements {};

/// `using lifecycle = keel::stages<...>;`: the stages a component takes part in. As an app's
/// second template argument: the app's stages, in the order they come up.
template <class... Stages>
struct stages {};

/// The usual stage: start() once every component is constructed, stop() before any is destroyed.
struct start_stop {
    static constexpr std::string_view name = "start_stop";
    template <class C>
        requires requires(C& c) { c.start(); }
    static void up(C& c) {
        c.start();
    }
    template <class C>
        requires requires(C& c) {
            { c.stop() } noexcept;
        }
    static void down(C& c) noexcept {
        c.stop();
    }
};

/// A named group of components, listed in a composition in place of them.
template <class... Components>
struct bundle {};

/// In a composition: components constructed before any keel::choice is made.
template <class... Components>
struct boot {};

/// The empty option of a keel::choice: nothing is built.
struct none {};

/// In a composition: an object the caller owns and passes to the app's constructor by reference.
template <class T>
struct external {};

/// Base class of a decision made once keel::boot<...> is constructed: exactly one option (a
/// component, a keel::bundle<...> or keel::none) is built. The derived class defines
/// `static selection choose(const T&...)`, each T a boot component or an external.
template <class... Options>
struct choice;  // defined in lists.hpp because of physical design limitations

/// Execution policy: everything on the calling thread (the default).
struct sequential {};
/// Execution policy: each listed component's constructor, stages and destructor on one thread of
/// its own, kept until the component is destroyed; the others on the calling thread.
template <class... Components>
struct own_thread {};
/// Execution policy: constructors and up stages of independent components at the same time;
/// down stages and destructors in reverse order on the calling thread.
struct parallel {};

/// The type of keel::disable_async_for_debugging.
struct disable_async {};
/// First argument of an app's constructor: everything on the calling thread, in construction order.
inline constexpr disable_async disable_async_for_debugging{};

}  // namespace keel
