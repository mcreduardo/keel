// The parts of an App<...> list (Layout): keel::Boot<...>, the main list, and each keel::Choice's options.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"
#include "lists.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <type_traits>

namespace keel {

namespace detail {

template <class T>
inline constexpr bool isBootEntry = false;
template <class... Cs>
inline constexpr bool isBootEntry<Boot<Cs...>> = true;

// False for an incomplete T.
template <class T>
constexpr bool isChoiceImpl() {
    if constexpr (std::is_class_v<T>) {
        return std::is_convertible_v<T*, ChoiceMarker*>;
    } else {
        return false;
    }
}
template <class T>
inline constexpr bool isChoice = isChoiceImpl<T>();

template <class... Options>
TypeList<Options...> optionsOfImpl(const Choice<Options...>*);
template <class Ch>
using OptionsOf = decltype(optionsOfImpl(static_cast<const Ch*>(nullptr)));

// An option's components: itself, a bundle's (in order), or none for keel::None. A choice or
// keel::Boot<...> as an option has none: it is InvalidOption.
template <class Option>
struct MembersImpl {
    using type = std::conditional_t<isChoice<Option> || isBootEntry<Option>, TypeList<>, TypeList<Option>>;
};
template <>
struct MembersImpl<None> {
    using type = TypeList<>;
};
template <class... Cs>
struct MembersImpl<Bundle<Cs...>> {
    using type = typename ExpandBundles<Bundle<Cs...>>::components;
};
template <class Option>
using MembersOf = typename MembersImpl<Option>::type;

template <class Options>
struct AllMembersImpl;
template <class... Options>
struct AllMembersImpl<TypeList<Options...>> {
    using type = Concat<TypeList<>, MembersOf<Options>...>;
};
template <class Ch>
using AllMembersOf = typename AllMembersImpl<OptionsOf<Ch>>::type;

template <class BootEntry>
struct BootMembers;
template <class... Cs>
struct BootMembers<Boot<Cs...>> {
    using type = typename ExpandBundles<Cs...>::components;
};
template <class BootEntries>
struct BootComponentsImpl;
template <class... Entries>
struct BootComponentsImpl<TypeList<Entries...>> {
    using type = Concat<TypeList<>, typename BootMembers<Entries>::type...>;
};

template <class Choices>
struct ChoiceMembers;
template <class... Chs>
struct ChoiceMembers<TypeList<Chs...>> {
    using type = Concat<TypeList<>, AllMembersOf<Chs>...>;
};

// Seen, then each type of List that isn't in it yet, in order.
template <class Seen, class List>
struct AppendNewImpl {
    using type = Seen;
};
template <class Seen, class T, class... Ts>
struct AppendNewImpl<Seen, TypeList<T, Ts...>>
    : AppendNewImpl<std::conditional_t<contains<T, Seen>, Seen, Append<Seen, T>>, TypeList<Ts...>> {};
template <class Seen, class List>
using AppendNew = typename AppendNewImpl<Seen, List>::type;

// Bit o: C is a member of option o.
template <class C, class Options>
inline constexpr std::uint64_t maskOf = 0;
template <class C, class... Options>
inline constexpr std::uint64_t maskOf<C, TypeList<Options...>> = [] {
    constexpr bool member[] = {false, contains<C, MembersOf<Options>>...};
    std::uint64_t mask = 0;
    for (std::size_t o = 0; o + 1 < std::size(member); ++o) {
        if (member[o + 1]) mask |= std::uint64_t{1} << o;
    }
    return mask;
}();

template <class Options>
inline constexpr std::size_t optionCount = 0;
template <class... Options>
inline constexpr std::size_t optionCount<TypeList<Options...>> = sizeof...(Options);

// Where each component is: in keel::Boot<...>, in the main list, or in options of choices.
template <class BootList, class MainList, class Choices>
struct Placement;
template <class... Bs, class... Ms, class... Chs>
struct Placement<TypeList<Bs...>, TypeList<Ms...>, TypeList<Chs...>> {
    using Choices = TypeList<Chs...>;
    static constexpr std::size_t choiceCount = sizeof...(Chs);
    using Masks = std::array<std::uint64_t, choiceCount>;
    static constexpr std::array<std::size_t, choiceCount> optionCounts{optionCount<OptionsOf<Chs>>...};
    static_assert(((optionCount<OptionsOf<Chs>> <= 64) && ...), "keel: a keel::Choice has at most 64 options");

    template <class C>
    static constexpr bool boot = (std::is_same_v<C, Bs> || ...);
    template <class C>
    static constexpr bool always = boot<C> || (std::is_same_v<C, Ms> || ...);
    template <class C>
    static constexpr Masks masks{maskOf<C, OptionsOf<Chs>>...};
};

template <class Entries>
struct Layout;
template <class... Entries>
struct Layout<TypeList<Entries...>> {
    using BootEntries = Concat<TypeList<>, std::conditional_t<isBootEntry<Entries>, TypeList<Entries>, TypeList<>>...>;
    using Choices = Concat<TypeList<>, std::conditional_t<isChoice<Entries>, TypeList<Entries>, TypeList<>>...>;
    using Main = Concat<TypeList<>, std::conditional_t<!isBootEntry<Entries> && !isChoice<Entries>, TypeList<Entries>,
                                                       TypeList<>>...>;
    using BootList = typename BootComponentsImpl<BootEntries>::type;
    using Listed = Concat<BootList, Main>;
    // Every component that may exist: keel::Boot<...>'s, the main list's, then each option member once.
    using Universe = AppendNew<Listed, typename ChoiceMembers<Choices>::type>;
    using Places = Placement<BootList, Main, Choices>;
};

}  // namespace detail

}  // namespace keel
