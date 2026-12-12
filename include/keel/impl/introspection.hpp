// What keel reports: keel::step, keel::timing, keel::graph, to_string(step), type_name<T>().
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "type_name.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <string_view>

namespace keel {

/// A lifecycle step of a component, as recorded in keel::timing.
enum class step { construct, up, down, destroy };

/// The name of a step: "construct", "up", "down" or "destroy".
constexpr std::string_view to_string(step s) noexcept {
    switch (s) {
        case step::construct:
            return "construct";
        case step::up:
            return "up";
        case step::down:
            return "down";
        case step::destroy:
            return "destroy";
    }
    return "?";
}

/// How long one lifecycle call of one component took; an entry of app::timings().
struct timing {
    std::string_view component;           // as in app::init_order()
    keel::step step = step::construct;
    std::string_view stage;               // the stage's name for up and down, else empty
    std::chrono::nanoseconds duration{};  // measured with std::chrono::steady_clock
    bool failed = false;                  // the call threw
};

/// How an edge of keel::graph uses its target.
enum class edge_kind { required, optional, after, all, optional_all, after_all };

/// A component of keel::graph.
struct node {
    std::string_view name;
    bool boot = false;            // in keel::boot<...>
    bool external = false;        // a keel::external<T>: owned by the caller
    std::string_view option_of;   // the keel::choice it is an option of, else empty
};

/// A dependency of keel::graph: nodes[from] uses (or comes after) nodes[to].
struct edge {
    std::size_t from = 0;
    std::size_t to = 0;
    edge_kind kind = edge_kind::required;
};

/// A composition as data, computed at compile time: nodes in construction order, and edges.
template <std::size_t N, std::size_t E>
struct graph {
    std::array<node, N> nodes;
    std::array<edge, E> edges;
};

namespace detail {
// Defined in type_name.hpp, which the single header places after this part.
template <class T>
constexpr std::string_view typeName();
}  // namespace detail

/// The name keel uses for T, as the compiler spells it.
template <class T>
constexpr std::string_view type_name() noexcept {
    return detail::typeName<T>();
}

}  // namespace keel
