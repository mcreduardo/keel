// Reading the lists a user writes (Split, ExpandBundles), and keel::choice.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "type_list.hpp"

#include <cstddef>
#include <type_traits>

namespace keel {

namespace detail {

// Lets keel know a type is a keel::choice without knowing its options.
struct ChoiceMarker {};

// Derives from keel::choice, publicly or not. False for an incomplete T.
template <class T>
constexpr bool isChoiceTypeImpl() {
    if constexpr (std::is_class_v<T>) {
        if constexpr (requires { sizeof(T); }) {
            return std::is_base_of_v<ChoiceMarker, T>;
        } else {
            return false;
        }
    } else {
        return false;
    }
}
template <class T>
inline constexpr bool isChoiceType = isChoiceTypeImpl<T>();

// An entry of keel::after<...>, as one entry of a component's list.
template <class T>
struct After {};

// How an entry uses the type it names.
enum class Use { required, optional, ordering, all, optionalAll, orderingAll };

// What an entry of a component's list names (`target`), and how (`use`).
template <class D, Use U = Use::required>
struct Split {
    using target = D;
    static constexpr Use use = U;
};
template <class T>
struct Split<optional<T>> : Split<T, Use::optional> {};
template <class T>
struct Split<After<T>> : Split<T, Use::ordering> {};
template <class I>
struct Split<all<I>> : Split<I, Use::all> {};
template <class I>
struct Split<optional<all<I>>> : Split<I, Use::optionalAll> {};
template <class I>
struct Split<After<all<I>>> : Split<I, Use::orderingAll> {};

template <class Entry, Use... uses>
inline constexpr bool usedAs = ((Split<Entry>::use == uses) || ...);
// The targets of the entries whose use is one of uses, in list order.
template <class Entries, Use... uses>
struct TargetsOfImpl;
template <class... Entries, Use... uses>
struct TargetsOfImpl<TypeList<Entries...>, uses...> {
    using type = Concat<
        std::conditional_t<usedAs<Entries, uses...>, TypeList<typename Split<Entries>::target>, TypeList<>>...>;
};
template <class Entries, Use... uses>
using TargetsOf = typename TargetsOfImpl<Entries, uses...>::type;

template <class T, template <class...> class K>
inline constexpr bool isSpecializationOf = false;
template <template <class...> class K, class... Ts>
inline constexpr bool isSpecializationOf<K<Ts...>, K> = true;

// keel's own vocabulary: never a component, never a dependency's target.
template <class T>
inline constexpr bool isMarker =
    Split<T>::use != Use::required || isSpecializationOf<T, after> || isSpecializationOf<T, implements> ||
    isSpecializationOf<T, stages> || isSpecializationOf<T, boot> || isSpecializationOf<T, external> ||
    isSpecializationOf<T, own_thread> || std::is_same_v<T, none> || std::is_same_v<T, sequential> ||
    std::is_same_v<T, parallel>;

// A type an entry may name: a class, not cv-qualified, not a marker. Anything else would never match.
template <class T>
inline constexpr bool couldBeComponent =
    std::is_class_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T> && !isMarker<T>;

template <class C>
inline constexpr bool isBundle = false;
template <class... Cs>
inline constexpr bool isBundle<bundle<Cs...>> = true;

// An entry that names a type a component can be or provide; any other is InvalidDependency.
template <class Entry>
inline constexpr bool validEntry = couldBeComponent<typename Split<Entry>::target> &&
                                   !isBundle<typename Split<Entry>::target> &&
                                   !isChoiceType<typename Split<Entry>::target>;
template <class... Entries>
using ValidTargets =
    Concat<std::conditional_t<validEntry<Entries>, TypeList<typename Split<Entries>::target>, TypeList<>>...>;

template <class List>
struct ValidTargetsOf;
template <class... Entries>
struct ValidTargetsOf<TypeList<Entries...>> {
    using type = ValidTargets<Entries...>;
};

// The class an entry is about, under its qualifiers and markers: keel::optional<const T&> is T.
template <class T>
struct StrippedImpl {
    using type = T;
};
template <class T>
struct StrippedImpl<optional<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<After<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<all<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<implements<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
using Stripped = typename StrippedImpl<std::remove_cvref_t<T>>::type;

// An entry as the user wrote it: keel::after<X> for an ordering entry.
template <class Entry>
struct Shown {
    using type = Entry;
};
template <class T>
struct Shown<After<T>> {
    using type = after<T>;
};

// An invalid entry about T: its accessors leave that one error alone.
template <class T, class... Entries>
inline constexpr bool invalidEntryOn =
    ((!validEntry<Entries> && std::is_same_v<Stripped<typename Split<Entries>::target>, Stripped<T>>) || ...);

// Of several invalid entries about one type, only the first is reported.
template <class T, class Entries>
struct FirstInvalidOnImpl;
template <class T, class... Entries>
struct FirstInvalidOnImpl<T, TypeList<Entries...>> {
    using type = FirstOr<Concat<std::conditional_t<!validEntry<Entries> &&
                                                       std::is_same_v<Stripped<typename Split<Entries>::target>, T>,
                                                   TypeList<Entries>, TypeList<>>...>,
                         void>;
};
template <class T, class Entries>
using FirstInvalidOn = typename FirstInvalidOnImpl<T, Entries>::type;

// A repeated bundle is expanded only the first time, so it is one DuplicateBundle<B>, not a
// duplicate of each of its components.
template <class Components, class RepeatedBundles = TypeList<>>
struct Expanded {
    using components = Components;
    using repeated = RepeatedBundles;
};

// Left to right, in place: a bundle's components take its position.
template <class Seen, class Repeated, class Out, class... Rest>
struct Expand : Expanded<Out, Repeated> {};
template <bool isB, class Seen, class Repeated, class Out, class First, class... Rest>
struct ExpandFirst : Expand<Seen, Repeated, Append<Out, First>, Rest...> {};
template <class Seen, class Repeated, class Out, class First, class... Rest>
struct Expand<Seen, Repeated, Out, First, Rest...>
    : ExpandFirst<isBundle<First>, Seen, Repeated, Out, First, Rest...> {};
template <class Seen, class Repeated, class Out, class... Inner, class... Rest>
struct ExpandFirst<true, Seen, Repeated, Out, bundle<Inner...>, Rest...>
    : std::conditional_t<
          contains<bundle<Inner...>, Seen>,
          Expand<Seen,
                 std::conditional_t<contains<bundle<Inner...>, Repeated>, Repeated, Append<Repeated, bundle<Inner...>>>,
                 Out, Rest...>,
          Expand<Append<Seen, bundle<Inner...>>, Repeated, Out, Inner..., Rest...>> {};

template <bool anyBundle, class... Cs>
struct ExpandImpl {
    using type = Expanded<TypeList<Cs...>>;
};
template <class... Cs>
struct ExpandImpl<true, Cs...> {
    using type = typename Expand<TypeList<>, TypeList<>, TypeList<>, Cs...>::Expanded;  // the base class
};
template <class... Cs>
using ExpandBundles = typename ExpandImpl<anyOf({isBundle<Cs>...}), Cs...>::type;

template <class T, class... Ts>
inline constexpr std::size_t indexIn = [] {
    constexpr bool same[] = {false, std::is_same_v<T, Ts>...};
    std::size_t i = 0;
    while (i < sizeof...(Ts) && !same[i + 1]) ++i;
    return i;
}();

}  // namespace detail

template <class... Options>
struct choice : detail::ChoiceMarker {
    /// Which option choose() picked; made by select<Option>().
    class selection {
    public:
        constexpr std::size_t index() const noexcept { return index_; }

    private:
        friend struct choice;
        constexpr explicit selection(std::size_t index) noexcept : index_(index) {}
        std::size_t index_;
    };

    template <class Option>
    static constexpr selection select() noexcept {
        static_assert((std::is_same_v<Option, Options> || ...),
                      "keel: select<Option>() needs one of this keel::choice's options, as listed");
        return selection(detail::indexIn<Option, Options...>);
    }
};

}  // namespace keel
