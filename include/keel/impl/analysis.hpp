// The analysis an app and keel::is_valid<...> share (Analysis).
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "layout.hpp"
#include "declarations.hpp"
#include "component_info.hpp"
#include "diagnostics.hpp"
#include "composition.hpp"

#include <array>
#include <cstddef>
#include <string_view>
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
    // NotAComponent need a complete class. An external is only held, so only its type is checked.
    template <class C, std::size_t I, bool external>
    static auto check() {
        using Info = ComponentInfo<C>;
        if constexpr (earlier<I> == 1) {
            return Outcome<DuplicateComponent<C>>{};
        } else if constexpr (earlier<I> > 1) {
            return Outcome<Passed>{};
        } else if constexpr (isChoiceType<C>) {
            return Outcome<MisplacedChoice<C>>{};
        } else if constexpr (!isComponentType<C>) {
            return Outcome<NotAComponent<C>>{};
        } else if constexpr (external) {
            return Outcome<Passed>{};
        } else if constexpr (std::is_abstract_v<C>) {
            return Outcome<AbstractComponent<C>>{};
        } else if constexpr (hiddenDeclaration<C>) {
            return Outcome<PrivateDeclaration<C>>{};
        } else if constexpr (std::is_same_v<typename Info::UsesDeclaration, Wrong<uses>>) {
            return Outcome<WrongDeclaration<C, uses<>>>{};
        } else if constexpr (std::is_same_v<typename Info::OrderingDeclaration, Wrong<after>>) {
            return Outcome<WrongDeclaration<C, after<>>>{};
        } else if constexpr (std::is_same_v<typename Info::ProvidesDeclaration, Wrong<implements>>) {
            return Outcome<WrongDeclaration<C, implements<>>>{};
        } else if constexpr (std::is_same_v<typename Info::LifecycleDeclaration, Wrong<stages>>) {
            return Outcome<WrongDeclaration<C, stages<>>>{};
        } else if constexpr (!std::is_void_v<FirstNotDerived<C>>) {
            return Outcome<NotDerivedFromInterface<C, FirstNotDerived<C>>>{};
        } else if constexpr (!std::is_nothrow_destructible_v<C>) {
            return Outcome<ThrowingDestructor<C>>{};
        } else if constexpr (!constructible<C>) {
            return Outcome<ConstructorMismatch<C, typename Info::UsesDeclaration>>{};
        } else {
            return Outcome<Passed>{};
        }
    }
    template <class C, std::size_t I, bool external>
    using Check = typename decltype(check<C, I, external>())::type;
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
template <class List, class Externals, class Indices>
struct ListOutcomes;
template <class... Cs, class Externals, std::size_t... Is>
struct ListOutcomes<ListInfo<Cs...>, Externals, std::index_sequence<Is...>> {
    using type = TypeList<typename ListInfo<Cs...>::template Check<Cs, Is, contains<Cs, Externals>>...>;
};

// A list with a duplicate is not checked further: the duplicate is the one error.
template <bool uniqueEntries, class Info, class C, class Entries = EntriesOf<C>>
struct ComponentOutcomes {
    using type = TypeList<DuplicateDependency<C>>;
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

// Stage S's up and down compile for C.
template <class C, class S>
concept canDo = requires(C& c) {
    S::up(c);
    { S::down(c) } noexcept;
};

// Each stage C takes part in that the app has is doable; a class written for keel that could do
// one of the app's stages declares its lifecycle (or opts out with keel::stages<>).
template <class C, class AppStages, class Declared = StagesOf<C>>
struct StageOutcomesOf;
template <class C, class... As, class... Ss>
struct StageOutcomesOf<C, TypeList<As...>, TypeList<Ss...>> {
    template <class S>
    using One = std::conditional_t<!contains<S, TypeList<As...>> || canDo<C, S>, Passed, CannotDoStage<C, S>>;
    using Undeclared = FirstOr<Concat<TypeList<>, std::conditional_t<canDo<C, As>, TypeList<As>, TypeList<>>...>, void>;
    static constexpr bool forgot =
        ComponentInfo<C>::writtenForKeel && !ComponentInfo<C>::nestedLifecycle && !std::is_void_v<Undeclared>;
    using type = Concat<TypeList<One<Ss>...>,
                        std::conditional_t<forgot, TypeList<UndeclaredLifecycle<C, Undeclared>>, TypeList<>>>;
};

// A stage some component takes part in and the app lacks: one error per stage, naming the components.
template <class S, class Components>
struct TakingPart;
template <class S, class... Cs>
struct TakingPart<S, TypeList<Cs...>> {
    using type = Concat<TypeList<>, std::conditional_t<contains<S, StagesOf<Cs>>, TypeList<Cs>, TypeList<>>...>;
};
template <class Missing, class Components>
struct MissingStages;
template <class... Ms, class Components>
struct MissingStages<TypeList<Ms...>, Components> {
    using type = TypeList<StageNotInApp<Ms, typename TakingPart<Ms, Components>::type>...>;
};
template <class AppStages, class Components>
struct StagesNotInApp;
template <class AppStages, class... Cs>
struct StagesNotInApp<AppStages, TypeList<Cs...>> {
    template <class Declared>
    struct Lacking;
    template <class... Ss>
    struct Lacking<TypeList<Ss...>> {
        using type = Concat<TypeList<>, std::conditional_t<contains<Ss, AppStages>, TypeList<>, TypeList<Ss>>...>;
    };
    using Missing = AppendNew<TypeList<>, Concat<TypeList<>, typename Lacking<StagesOf<Cs>>::type...>>;
    using type = typename MissingStages<Missing, TypeList<Cs...>>::type;
};

template <class AppStages, class Components, class Externals>
struct StageOutcomes {
    using type = TypeList<>;  // AppStages void: a composition checked on its own
};
template <class S>
concept isStage = requires { std::string_view{S::name}; };
// The app's own list: each a stage, each once, at most 64. If not, the components aren't checked against it.
template <class AppStages>
struct AppStageOutcomes;
template <class... As>
struct AppStageOutcomes<TypeList<As...>> {
    using type = Concat<TypeList<std::conditional_t<(sizeof...(As) > 64), TooManyStages<>, Passed>>,
                        TypeList<std::conditional_t<!isStage<As>, NotAStage<As>,
                                                    std::conditional_t<(CountIn<As, TypeList<As...>>::value > 1),
                                                                       DuplicateStage<As>, Passed>>...>>;
};
template <class... As, class... Cs, class Externals>
struct StageOutcomes<TypeList<As...>, TypeList<Cs...>, Externals> {
    using Own = typename AppStageOutcomes<TypeList<As...>>::type;
    using type = typename std::conditional_t<
        allPassed<Own>,
        std::type_identity<Concat<typename StagesNotInApp<TypeList<As...>, TypeList<Cs...>>::type,
                                  typename StageOutcomesOf<Cs, TypeList<As...>>::type...>>,
        std::type_identity<Own>>::type;
};

// choose()'s signature: `static selection choose(const T&...)`.
template <class F, class Pick>
struct ChooseSignature {
    static constexpr bool valid = false;
    using Reads = TypeList<>;
};
template <class R, class... Ps, class Pick>
struct ChooseSignature<R (*)(Ps...), Pick> {
    static constexpr bool valid =
        std::is_same_v<R, Pick> && ((std::is_lvalue_reference_v<Ps> && std::is_const_v<std::remove_reference_t<Ps>>) && ...);
    using Reads = TypeList<std::remove_cvref_t<Ps>...>;
};
template <class R, class... Ps, class Pick>
struct ChooseSignature<R (*)(Ps...) noexcept, Pick> : ChooseSignature<R (*)(Ps...), Pick> {};
template <class Ch>
constexpr auto chooseOf() {
    if constexpr (requires { &Ch::choose; }) {
        return ChooseSignature<decltype(&Ch::choose), typename Ch::selection>{};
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
    template <std::size_t I>
    static constexpr std::size_t earlier = [] {
        constexpr bool same[] = {false, std::is_same_v<Chs, std::tuple_element_t<I, std::tuple<Chs...>>>...};
        std::size_t n = 0;
        for (std::size_t j = 0; j < I; ++j) n += same[j + 1] ? 1 : 0;
        return n;
    }();
    template <class Ch, std::size_t I>
    using Once = std::conditional_t<earlier<I> == 1, DuplicateComponent<Ch>,
                                    std::conditional_t<optionCount<OptionsOf<Ch>> == 0, EmptyChoice<Ch>,
                                                       std::conditional_t<(optionCount<OptionsOf<Ch>> > 64),
                                                                          TooManyOptions<Ch>, Passed>>>;
    template <class Indices>
    struct Each;
    template <std::size_t... Is>
    struct Each<std::index_sequence<Is...>> {
        using type = TypeList<Once<Chs, Is>...>;
    };
    using type = Concat<TypeList<std::conditional_t<(listSize<typename L::BootEntries> > 1), BootListedTwice<>, Passed>>,
                        typename Each<std::index_sequence_for<Chs...>>::type,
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
template <class List, class Externals>
struct WithoutImpl;
template <class... Cs, class Externals>
struct WithoutImpl<TypeList<Cs...>, Externals> {
    using type = Concat<TypeList<>, std::conditional_t<contains<Cs, Externals>, TypeList<>, TypeList<Cs>>...>;
};

// The graph analysis runs only on a list of distinct, well-formed components, so a list that
// isn't one reports that and nothing else (the components' checks read their declarations).
// The list is the externals, keel::boot<...>'s components, the main list's, then each choice's
// options'. BootNotNeeded comes last, and only if nothing else failed: it would follow from most
// mistakes. AppStages: the app's stages (a TypeList), or void for a composition on its own.
template <class Expansion, class AppStages>
struct Analysis;
template <class... Entries, class... Repeated, class AppStages>
struct Analysis<Expanded<TypeList<Entries...>, TypeList<Repeated...>>, AppStages> {
    using L = Layout<TypeList<Entries...>>;
    using Universe = typename L::Universe;
    using Externals = typename L::Externals;
    using List = typename UniverseInfo<Universe>::type;
    using OfList = Concat<typename ListOutcomes<List, Externals, std::make_index_sequence<List::size>>::type,
                          typename ListingOutcomes<L>::type>;
    static constexpr bool wellFormed = allPassed<OfList>;
    using Components = std::conditional_t<wellFormed, Universe, TypeList<>>;
    using Constructed = typename WithoutImpl<Components, Externals>::type;
    using Info = Composition<Components, typename L::Places>;

    using Checked = Concat<TypeList<DuplicateBundle<Repeated>...>, OfList,
                           typename ComponentsOutcomes<Info, Constructed>::type,
                           typename StageOutcomes<AppStages, Constructed, Externals>::type,
                           TypeList<std::conditional_t<(List::size > listSize<Externals>), Passed, EmptyComposition<>>,
                                    std::conditional_t<Info::acyclic, Passed, DependencyCycle<typename Info::Cycle>>>>;
    // Instantiated only when they apply: std::conditional_t picks a type, ::type is read after.
    using Chosen = typename std::conditional_t<wellFormed && Info::acyclic,
                                               AllChooseOutcomes<Info, typename L::Choices>,
                                               std::type_identity<TypeList<>>>::type;
    // An app reports them (Report), keel::is_valid<...> returns ok.
    using Outcomes = Concat<Checked, Chosen,
                            typename std::conditional_t<allPassed<Checked> && allPassed<Chosen>,
                                                        BootOutcomes<Info, typename L::Choices, typename L::BootList>,
                                                        std::type_identity<TypeList<>>>::type>;
    static constexpr bool ok = allPassed<Outcomes>;
};

}  // namespace detail

}  // namespace keel
