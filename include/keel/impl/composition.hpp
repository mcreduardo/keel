// A composition as a whole (Composition): providers, entry checks, graph and construction order.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "lists.hpp"
#include "declarations.hpp"
#include "component_info.hpp"
#include "diagnostics.hpp"
#include "graph.hpp"

#include <array>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

namespace keel {

namespace detail {

// Whether C provides I: it lists I in keel::implements<...>, and derives from it publicly
// (notDerived: listed, but C can't be used as an I). The mistakes come last (`>= notDerived`).
enum class Provision : unsigned char { none, declared, notDerived };
template <class C, class I>
constexpr Provision provisionOf() {
    if constexpr (!couldBeComponent<I> || !contains<I, ProvidesOf<C>>) {
        return Provision::none;
    } else {
        return std::is_convertible_v<C*, I*> ? Provision::declared : Provision::notDerived;
    }
}
template <class C, class I>
inline constexpr Provision provision = provisionOf<C, I>();

// Reported per mistaken provider.
template <class C, class I>
inline constexpr bool brokenProvider = provision<C, I> >= Provision::notDerived;
template <class C, class I>
using ProviderFailure = NotDerivedFromInterface<C, I>;

// A C that lists T but can't be used as a T counts too, so NotDerivedFromInterface is the one error.
template <class T, class C>
inline constexpr bool isProvider = std::is_same_v<T, C> || contains<T, ProvidesOf<C>>;

template <class T, class Entry>
inline constexpr bool isDependencyOn = validEntry<Entry> && std::is_same_v<typename Split<Entry>::target, T>;
template <class T, class Entries>
inline constexpr bool hasDependencyOn = false;
template <class T, class... Entries>
inline constexpr bool hasDependencyOn<T, TypeList<Entries...>> = (isDependencyOn<T, Entries> || ...);
// A list with a duplicate isn't checked further.
template <class T, class C>
inline constexpr bool dependsOn = uniqueEntriesOf<C> && hasDependencyOn<T, EntriesOf<C>>;

template <class List>
struct ProviderFailuresOf;
template <class... Failures>
struct ProviderFailuresOf<TypeList<Failures...>> {
    using type = ProviderFailures<Failures...>;
};

template <class List, std::size_t I>
struct AtOrVoidImpl {
    using type = void;
};
template <class T, class... Ts, std::size_t I>
struct AtOrVoidImpl<TypeList<T, Ts...>, I> : AtOrVoidImpl<TypeList<Ts...>, I - 1> {};
template <class T, class... Ts>
struct AtOrVoidImpl<TypeList<T, Ts...>, 0> {
    using type = T;
};
template <class List, std::size_t I>
using AtOrVoid = typename AtOrVoidImpl<List, I>::type;

// What a lookup of one T resolves to, where the one looking is; each place reports its own diagnostic.
enum class Resolution : unsigned char {
    single,     // exactly one provider whenever the one looking is there
    partial,    // at most one, but only in some options of choices
    none,
    ambiguous,  // possibly several at once
    broken      // a provider that can't be used as a T
};

template <class List, class Places>
struct Composition;

template <class... Cs, class PlacesT>
struct Composition<TypeList<Cs...>, PlacesT> {
    static constexpr std::size_t size = sizeof...(Cs);
    using Row = std::array<bool, size>;

    template <std::size_t I>
    using At = std::tuple_element_t<I, std::tuple<Cs...>>;

    static constexpr std::size_t count(const Row& row) {
        std::size_t n = 0;
        for (bool b : row) n += b ? 1 : 0;
        return n;
    }

    template <class T>
    static constexpr Row providers{isProvider<T, Cs>...};
    template <class T>
    static constexpr std::size_t providerCount = count(providers<T>);

    // KeepIf is spelled out at each use: GCC 11 crashes on a member alias template with a
    // std::array template parameter.
    using Indices = std::make_index_sequence<size>;
    template <class T>
    using Providers = typename KeepIf<TypeList<Cs...>, providers<T>, Indices>::type;

    // Where each component is (layout.hpp): keel::boot<...> (or external), always, or the
    // options of each choice that contain it (bit o of masks[i][k]).
    using Places = PlacesT;
    static constexpr std::size_t choiceCount = Places::choiceCount;
    static constexpr Row external{Places::template external<Cs>...};
    static constexpr Row boot{Places::template boot<Cs>...};
    static constexpr Row always{Places::template always<Cs>...};
    static constexpr std::array<typename Places::Masks, size> masks{Places::template masks<Cs>...};

    // How many providers exist in a run: at least one for sure, and at most `most`. Choice k is
    // fixed to option o when the one looking is in that option; k == choiceCount fixes none.
    struct Bounds {
        bool sure;
        std::size_t most;
    };
    static constexpr Bounds boundsIn(const Row& p, std::size_t fixedChoice, std::size_t fixedOption) {
        std::size_t certain = 0;
        std::size_t optional = 0;
        for (std::size_t i = 0; i < size; ++i) {
            if (p[i]) ++(always[i] ? certain : optional);
        }
        bool sure = certain > 0;
        std::size_t most = 0;  // a provider in several choices counts in each: capped below
        for (std::size_t k = 0; k < choiceCount; ++k) {
            std::size_t best = 0;
            bool covered = true;
            for (std::size_t o = 0; o < Places::optionCounts[k]; ++o) {
                if (k == fixedChoice && o != fixedOption) continue;
                std::size_t n = 0;
                for (std::size_t i = 0; i < size; ++i) {
                    if (p[i] && !always[i] && ((masks[i][k] >> o) & 1) != 0) ++n;
                }
                best = n > best ? n : best;
                covered = covered && n > 0;
            }
            most += best;
            sure = sure || covered;
        }
        return {sure, certain + (most < optional ? most : optional)};
    }
    // In every run the user (index; size for the composition root) is part of.
    static constexpr Bounds boundsFor(const Row& p, std::size_t user) {
        if (user == size || always[user]) return boundsIn(p, choiceCount, 0);
        Bounds out{true, 0};
        for (std::size_t k = 0; k < choiceCount; ++k) {
            for (std::size_t o = 0; o < Places::optionCounts[k]; ++o) {
                if (((masks[user][k] >> o) & 1) == 0) continue;
                const Bounds b = boundsIn(p, k, o);
                out.sure = out.sure && b.sure;
                out.most = b.most > out.most ? b.most : out.most;
            }
        }
        return out;
    }

    template <class T>
    static constexpr Resolution resolutionFor(std::size_t user) {
        if (brokenCount<T> > 0) return Resolution::broken;
        if (providerCount<T> == 0) return Resolution::none;
        const Bounds b = boundsFor(providers<T>, user);
        if (b.most > 1) return Resolution::ambiguous;
        return b.sure ? Resolution::single : Resolution::partial;
    }
    // user: the index of the component looking, or size for the composition root.
    template <class T, std::size_t user = size>
    static constexpr Resolution resolution = resolutionFor<T>(user);

    // Some provider of T is in an option: which one exists is known after the choices.
    template <class T>
    static constexpr bool chosen = [] {
        for (std::size_t i = 0; i < size; ++i) {
            if (providers<T>[i] && !always[i]) return true;
        }
        return false;
    }();
    // The choice named in diagnostics: one an option of which holds a provider of T, preferring one
    // the user (index; size for the root) isn't inside, whose picks can leave the user without T.
    template <class T, std::size_t user = size>
    static constexpr std::size_t choiceIndexOf = [] {
        std::size_t first = choiceCount;
        for (std::size_t k = 0; k < choiceCount; ++k) {
            for (std::size_t i = 0; i < size; ++i) {
                if (!providers<T>[i] || always[i] || masks[i][k] == 0) continue;
                if (user == size || masks[user][k] == 0) return k;
                if (first == choiceCount) first = k;
            }
        }
        return first;
    }();
    template <class T, std::size_t user = size>
    using ChoiceOf = AtOrVoid<typename Places::Choices, choiceIndexOf<T, user>>;
    // A boot component may only use boot components.
    template <class T>
    static constexpr bool outsideBoot = [] {
        for (std::size_t i = 0; i < size; ++i) {
            if (providers<T>[i] && !boot[i]) return true;
        }
        return false;
    }();

    // What a lookup of T finds, in init order.
    template <class T>
    static constexpr std::array<std::size_t, providerCount<T>> providersInOrderOf() {
        std::array<std::size_t, providerCount<T>> out{};
        std::size_t n = 0;
        for (std::size_t k = 0; k < size && n < out.size(); ++k) {
            if (providers<T>[order.index[k]]) out[n++] = order.index[k];
        }
        return out;
    }
    template <class T>
    static constexpr std::array<std::size_t, providerCount<T>> providersInOrder = providersInOrderOf<T>();

    // Each broken provider is reported once, at the first dependency on T (else at the root);
    // the other dependencies on T pass, since their errors would follow from it.
    template <class T>
    static constexpr Row broken{brokenProvider<Cs, T>...};
    template <class T>
    static constexpr std::size_t brokenCount = count(broken<T>);
    template <class T>
    using Broken = typename ProviderFailuresOf<
        typename KeepIf<TypeList<ProviderFailure<Cs, T>...>, broken<T>, Indices>::type>::type;

    template <class T>
    static constexpr Row dependents{(dependsOn<T, Cs> && !Places::template external<Cs>)...};
    template <class T>
    static constexpr std::size_t dependentCount = count(dependents<T>);
    static constexpr std::size_t first(const Row& row) {
        std::size_t i = 0;
        while (i < size && !row[i]) ++i;
        return i;
    }
    template <class C>
    static constexpr std::size_t index = first(Row{std::is_same_v<C, Cs>...});
    // C reports them; its list is unique, so the entry checked is its only one on T.
    template <class C, class T>
    static constexpr bool reportsBroken = first(dependents<T>) == index<C>;
    template <class T>
    using RootBroken = std::conditional_t<(brokenCount<T> == 0 || dependentCount<T> > 0), Passed, Broken<T>>;

    // For a dependency of C on T: the likely forgotten keel::implements<T>.
    template <class C, class T>
    static constexpr Row derived{(!std::is_same_v<C, Cs> && !isProvider<T, Cs> && convertsTo<Cs, T>())...};
    template <class C, class T>
    using Derived = typename KeepIf<TypeList<Cs...>, derived<C, T>, Indices>::type;

    // Passed if fine, else the named failure (diagnostics.hpp), wrapped in an Outcome<>. The
    // types a failure names are defaulted template parameters of this function: MSVC prints
    // those as the types, but an alias, or a class template's parameter, by its name.
    template <class Self, class Entry, class C = typename Self::type, class T = typename Split<Entry>::target>
    static auto check() {
        constexpr Use use = Split<Entry>::use;
        constexpr bool collection = use == Use::all || use == Use::optionalAll || use == Use::orderingAll;
        if constexpr (!validEntry<Entry>) {
            if constexpr (isSpecializationOf<Entry, after>) {
                return Outcome<OrderingInUses<C, Entry>>{};
            } else if constexpr (std::is_same_v<Entry, FirstInvalidOn<Stripped<T>, EntriesOf<C>>>) {
                return Outcome<InvalidDependency<C, typename Shown<Entry>::type>>{};
            } else {
                return Outcome<Passed>{};  // one error per type the list is wrong about
            }
        } else if constexpr (resolution<T, index<C>> == Resolution::broken) {
            if constexpr (reportsBroken<C, T>) {
                return Outcome<Broken<T>>{};
            } else {
                return Outcome<Passed>{};
            }
        } else if constexpr (boot[index<C>] && outsideBoot<T> && !isProvider<T, C>) {
            return Outcome<BootDependsOnMain<C, T>>{};
        } else if constexpr (resolution<T, index<C>> == Resolution::none || collection) {
            return checkAbsent<C, T, use>();
        } else if constexpr (isProvider<T, C>) {
            return Outcome<Passed>{};  // C depends on itself: the cycle is the one error
        } else if constexpr (resolution<T, index<C>> == Resolution::ambiguous) {
            return Outcome<AmbiguousDependency<C, T, Providers<T>>>{};
        } else if constexpr (resolution<T, index<C>> == Resolution::partial && use == Use::required) {
            return Outcome<NotInEveryRun<C, T, ChoiceOf<T, index<C>>>>{};
        } else {
            return Outcome<Passed>{};
        }
    }
    // No provider of T, or a collection. A component that derives from T without providing it
    // is the likely mistake. A provider of T that lists a collection of T is a cycle, reported as one.
    template <class C, class T, Use use, class Subclass = FirstOr<Derived<C, T>, void>>
    static auto checkAbsent() {
        if constexpr (!std::is_void_v<Subclass> && !std::is_void_v<FirstInvalidOn<T, EntriesOf<Subclass>>>) {
            return Outcome<Passed>{};  // Subclass's own list is wrong about T: that is the one error
        } else if constexpr (!std::is_void_v<Subclass>) {
            return Outcome<UndeclaredProvider<C, T, Subclass>>{};
        } else if constexpr (use == Use::required) {
            return Outcome<MissingDependency<C, T>>{};
        } else if constexpr (use == Use::all && providerCount<T> == 0) {
            return Outcome<MissingProvider<C, T>>{};
        } else if constexpr (use == Use::all && !isProvider<T, C> && !boundsFor(providers<T>, index<C>).sure) {
            return Outcome<NotInEveryRun<C, T, ChoiceOf<T, index<C>>>>{};
        } else {
            return Outcome<Passed>{};  // absent and optional or ordering only, or a collection
        }
    }
    template <class C, class Entry>
    using Check = typename decltype(check<std::type_identity<C>, Entry>())::type;

    // A collection: every provider, C included (a cycle). An entry on one T: C itself if it
    // provides T (a cycle, whatever the others), else none if several may exist at once, so
    // it is reported as ambiguous, not as a cycle too.
    template <class C, class Entry>
    static constexpr Row edgesOf() {
        using T = typename Split<Entry>::target;
        constexpr Use use = Split<Entry>::use;
        Row row{};
        if constexpr (!validEntry<Entry>) {
            // InvalidDependency: no edges
        } else if constexpr (use == Use::all || use == Use::optionalAll || use == Use::orderingAll) {
            row = providers<T>;
        } else if constexpr (isProvider<T, C>) {
            row[index<C>] = true;
        } else if constexpr (boundsFor(providers<T>, index<C>).most <= 1) {
            row = providers<T>;
        }
        return row;
    }
    static constexpr void addTo(Row& row, const Row& edges) {
        for (std::size_t i = 0; i < size; ++i) row[i] = row[i] || edges[i];
    }
    template <class C, class... Entries>
    static constexpr Row rowOf(TypeList<Entries...>) {
        Row row{};
        (addTo(row, edgesOf<C, Entries>()), ...);
        return row;
    }
    // One constant per component, so the compiler's constexpr step limit applies per row.
    template <class C>
    static constexpr Row row = Places::template external<C> ? Row{} : rowOf<C>(EntriesOf<C>{});

    static constexpr Graph<size> graph{row<Cs>...};
    static constexpr TopologicalOrder<size> order = topologicalOrder(graph, boot);  // keel::Boot<...> first
    static constexpr bool acyclic = order.count == size;
    static constexpr Row onCycle = acyclic ? Row{} : componentsOnCycles(graph, order.placed);

    using Cycle = typename KeepIf<TypeList<Cs...>, onCycle, Indices>::type;
    using Sorted = std::conditional_t<
        acyclic, typename Reorder<TypeList<Cs...>, order.index, std::make_index_sequence<size>>::type, TypeList<Cs...>>;
};

}  // namespace detail

}  // namespace keel
