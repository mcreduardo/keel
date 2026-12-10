// The analysis keel::compose<...> and keel::isValid<...> share (Analysis).
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "layout.hpp"
#include "component_info.hpp"
#include "diagnostics.hpp"
#include "composition.hpp"

#include <array>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

namespace keel {

namespace detail {

template <class... Cs>
struct ListInfo {
    static constexpr std::size_t size = sizeof...(Cs);
    static constexpr std::array<TypeId, size> ids{typeId<Cs>()...};

    // Compares types, not ids: GCC 11 doesn't compare addresses of different objects at compile time.
    template <std::size_t I>
    static constexpr std::size_t earlier = [] {
        using T = std::tuple_element_t<I, std::tuple<Cs...>>;
        constexpr bool same[] = {std::is_same_v<Cs, T>...};
        std::size_t n = 0;
        for (std::size_t j = 0; j < I; ++j) n += same[j] ? 1 : 0;
        return n;
    }();

    // A type listed twice is reported once, at its second entry. The traits after
    // NotAComponent need a complete class.
    template <class C, std::size_t I>
    static auto check() {
        if constexpr (earlier<I> == 1) {
            return Outcome<DuplicateComponent<C>>{};
        } else if constexpr (earlier<I> > 1) {
            return Outcome<Passed>{};
        } else if constexpr (!derivesFromComponent<C>) {
            return Outcome<NotAComponent<C>>{};
        } else if constexpr (hiddenBase<AsyncInit, C>) {
            return Outcome<InaccessibleBase<C, AsyncInit>>{};
        } else if constexpr (hiddenBase<AsyncStart, C>) {
            return Outcome<InaccessibleBase<C, AsyncStart>>{};
        } else if constexpr (std::is_abstract_v<C>) {
            return Outcome<AbstractComponent<C>>{};
        } else {
            return Outcome<Passed>{};
        }
    }
    template <class C, std::size_t I>
    using Check = typename decltype(check<C, I>())::type;
};

template <class List>
struct UniverseInfo;
template <class... Cs>
struct UniverseInfo<TypeList<Cs...>> {
    using type = ListInfo<Cs...>;
};
template <class List>
inline constexpr std::size_t listSize = 0;
template <class... Ts>
inline constexpr std::size_t listSize<TypeList<Ts...>> = sizeof...(Ts);

// The outcomes, each Passed or a failure, in the order they are reported.
template <class List, class Indices>
struct ListOutcomes;
template <class... Cs, std::size_t... Is>
struct ListOutcomes<ListInfo<Cs...>, std::index_sequence<Is...>> {
    using type = TypeList<typename ListInfo<Cs...>::template Check<Cs, Is>...>;
};

// A list with a duplicate is not checked further: the duplicate is the one error.
template <bool uniqueEntries, class Info, class C, class Entries = EntriesOf<C>>
struct ComponentOutcomes {
    using type = TypeList<ComponentListCheck<ComponentOf<C>>>;
};
template <class Info, class C, class... Entries>
struct ComponentOutcomes<true, Info, C, TypeList<Entries...>> {
    using type = TypeList<typename Info::template Check<C, Entries>...>;
};
template <class Info, class List>
struct ComponentsOutcomes;
template <class Info, class... Cs>
struct ComponentsOutcomes<Info, TypeList<Cs...>> {
    using type = Concat<TypeList<>, typename ComponentOutcomes<uniqueEntriesOf<Cs>, Info, Cs>::type...>;
};

// choose()'s signature: `static Pick choose(T&...)`, each T a reference.
template <class F, class Pick>
struct ChooseSignature {
    static constexpr bool valid = false;
    using Reads = TypeList<>;
};
template <class R, class... Ps, class Pick>
struct ChooseSignature<R (*)(Ps...), Pick> {
    static constexpr bool valid = std::is_same_v<R, Pick> && (std::is_lvalue_reference_v<Ps> && ...);
    using Reads = TypeList<std::remove_cvref_t<Ps>...>;
};
template <class R, class... Ps, class Pick>
struct ChooseSignature<R (*)(Ps...) noexcept, Pick> : ChooseSignature<R (*)(Ps...), Pick> {};
template <class Ch>
constexpr auto chooseOf() {
    if constexpr (requires { &Ch::choose; }) {
        return ChooseSignature<decltype(&Ch::choose), typename Ch::Pick>{};
    } else {
        return ChooseSignature<void, void>{};
    }
}
template <class Ch>
using ChooseOf = decltype(chooseOf<Ch>());

// T is in keel::Boot<...>, or provided by exactly one component there.
template <class Info, class T>
inline constexpr bool readableAtBoot = Info::template resolution<T> == Resolution::single && !Info::template chosen<T> &&
                                       !Info::template outsideBoot<T>;

template <class Info, class Ch, class Reads = typename ChooseOf<Ch>::Reads>
struct ChooseOutcomes;
template <class Info, class Ch, class... Ts>
struct ChooseOutcomes<Info, Ch, TypeList<Ts...>> {
    using type = std::conditional_t<
        !ChooseOf<Ch>::valid, TypeList<BadChoose<Ch>>,
        TypeList<std::conditional_t<readableAtBoot<Info, Ts>, Passed, ChooseReadsOutsideBoot<Ch, Ts>>...>>;
};

// Each option once, and none a choice or a keel::Boot<...>; option members not listed elsewhere.
template <class Ch, class Listed, class Options = OptionsOf<Ch>>
struct OptionOutcomes;
template <class Ch, class Listed, class... Os>
struct OptionOutcomes<Ch, Listed, TypeList<Os...>> {
    template <class O>
    static constexpr std::size_t times = (0 + ... + (std::is_same_v<O, Os> ? 1 : 0));
    template <class O>
    static constexpr bool invalid = isChoice<O> || isBootEntry<O> || times<O> > 1;
    template <class Members>
    struct ListedMembers;
    template <class... Ms>
    struct ListedMembers<TypeList<Ms...>> {
        using type = TypeList<std::conditional_t<contains<Ms, Listed>, ListedAndOption<Ch, Ms>, Passed>...>;
    };
    using type = Concat<TypeList<std::conditional_t<invalid<Os>, InvalidOption<Ch, Os>, Passed>...>,
                        typename ListedMembers<AllMembersOf<Ch>>::type>;
};

// The boot components that some choose() reads, directly or through their dependencies.
template <class Info, class Choices>
struct BootReach;
template <class Info, class... Chs>
struct BootReach<Info, TypeList<Chs...>> {
    template <class Reads>
    struct Seeds;
    template <class... Ts>
    struct Seeds<TypeList<Ts...>> {
        static constexpr typename Info::Row row = [] {
            typename Info::Row out{};
            (Info::addTo(out, Info::template providers<Ts>), ...);
            return out;
        }();
    };
    static constexpr typename Info::Row reached = [] {
        typename Info::Row out{};
        (Info::addTo(out, Seeds<typename ChooseOf<Chs>::Reads>::row), ...);
        for (bool grew = true; grew;) {
            grew = false;
            for (std::size_t i = 0; i < Info::size; ++i) {
                if (!out[i]) continue;
                for (std::size_t j = 0; j < Info::size; ++j) {
                    if (Info::graph[i][j] && !out[j]) out[j] = grew = true;
                }
            }
        }
        return out;
    }();
};
template <class Info, class Choices, class Boot>
struct BootOutcomes;
template <class Info, class Choices, class... Bs>
struct BootOutcomes<Info, Choices, TypeList<Bs...>> {
    using type = TypeList<std::conditional_t<BootReach<Info, Choices>::reached[Info::template index<Bs>], Passed,
                                             BootNotNeeded<Bs>>...>;
};

template <class L, class Choices = typename L::Choices>
struct ListingOutcomes;
template <class L, class... Chs>
struct ListingOutcomes<L, TypeList<Chs...>> {
    using type = Concat<TypeList<std::conditional_t<(listSize<typename L::BootEntries> > 1), BootListedTwice<>, Passed>>,
                        typename OptionOutcomes<Chs, typename L::Listed>::type...>;
};
template <class Info, class Choices>
struct AllChooseOutcomes;
template <class Info, class... Chs>
struct AllChooseOutcomes<Info, TypeList<Chs...>> {
    using type = Concat<TypeList<>, typename ChooseOutcomes<Info, Chs>::type...>;
};

// The graph analysis runs only on a list of distinct, concrete components, so a list that
// isn't one reports that and nothing else (naming the components' checks reads their lists).
// The list is keel::Boot<...>'s components, the main list's, then each choice's options'.
// BootNotNeeded comes last, and only if nothing else failed: it would follow from most mistakes.
template <class Expansion>
struct Analysis;
template <class... Entries, class... Repeated>
struct Analysis<Expanded<TypeList<Entries...>, TypeList<Repeated...>>> {
    using L = Layout<TypeList<Entries...>>;
    using Universe = typename L::Universe;
    using List = typename UniverseInfo<Universe>::type;
    using OfList = Concat<typename ListOutcomes<List, std::make_index_sequence<List::size>>::type,
                          typename ListingOutcomes<L>::type>;
    static constexpr bool wellFormed = allPassed<OfList>;
    using Components = std::conditional_t<wellFormed, Universe, TypeList<>>;
    using Info = Composition<Components, typename L::Places>;

    using Checked = Concat<TypeList<DuplicateBundle<Repeated>...>, OfList,
                           typename ComponentsOutcomes<Info, Components>::type,
                           TypeList<std::conditional_t<(List::size > 0), Passed, EmptyComposition<>>,
                                    std::conditional_t<Info::acyclic, Passed, DependencyCycle<typename Info::Cycle>>>>;
    // Instantiated only when they apply: std::conditional_t picks a type, ::type is read after.
    using Chosen = typename std::conditional_t<wellFormed && Info::acyclic,
                                               AllChooseOutcomes<Info, typename L::Choices>,
                                               std::type_identity<TypeList<>>>::type;
    // compose<...> reports them (Report), keel::isValid<...> returns ok.
    using Outcomes = Concat<Checked, Chosen,
                            typename std::conditional_t<allPassed<Checked> && allPassed<Chosen>,
                                                        BootOutcomes<Info, typename L::Choices, typename L::BootList>,
                                                        std::type_identity<TypeList<>>>::type>;
    static constexpr bool ok = allPassed<Outcomes>;
};

}  // namespace detail

}  // namespace keel
