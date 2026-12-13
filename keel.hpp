// keel.hpp: application-level components with declared dependencies.
//
// Single header, C++20, no RTTI.
// Generated from include/keel/ by tools/amalgamate.py; do not edit.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <mutex>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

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

/// Human-readable type name at compile time, without RTTI.
template <class T>
constexpr std::string_view typeName() {
#if defined(__clang__)
    // "... typeName() [T = Logger]": ends at the last ']' (the name may contain ']' and ';').
    constexpr std::string_view f = __PRETTY_FUNCTION__;
    constexpr auto begin = f.find("T = ") + 4;
    return f.substr(begin, f.rfind(']') - begin);
#elif defined(__GNUC__)
    // "... typeName() [with T = Logger; std::string_view = ...]": ends where the typedef is listed,
    // searched from the end (the name may contain ';' and ']'), else at the last ']'.
    constexpr std::string_view f = __PRETTY_FUNCTION__;
    constexpr auto begin = f.find("T = ") + 4;
    constexpr auto typedefs = f.rfind("; std::string_view = ");
    constexpr auto end = typedefs != std::string_view::npos && typedefs > begin ? typedefs : f.rfind(']');
    return f.substr(begin, end - begin);
#elif defined(_MSC_VER)
    // "... __cdecl keel::detail::typeName<class Logger>(void)"
    constexpr std::string_view f = __FUNCSIG__;
    constexpr auto begin = f.find("typeName<") + 9;
    constexpr auto end = f.rfind(">(void)");
    std::string_view name = f.substr(begin, end - begin);
    for (std::string_view prefix : {"class ", "struct ", "enum "}) {
        if (name.starts_with(prefix)) return name.substr(prefix.size());
    }
    return name;
#else
    return "<unknown type>";
#endif
}

using TypeId = const void*;

// Not const: the linker may merge identical read-only constants (MSVC /OPT:ICF), giving two
// types the same id.
template <class T>
struct TypeIdTag {
    static inline char tag{};
};

/// A unique id per type without RTTI: the address of a per-type variable.
template <class T>
constexpr TypeId typeId() noexcept {
    return &TypeIdTag<T>::tag;
}

inline std::string concat(std::initializer_list<std::string_view> parts) {
    std::string out;
    for (std::string_view p : parts) out += p;
    return out;
}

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

namespace detail {

// What an entry of keel::uses<...> is handed over as.
template <class E>
struct HandedImpl {
    using type = E&;
};
template <class T>
struct HandedImpl<optional<T>> {
    using type = T*;
};
template <class I>
struct HandedImpl<all<I>> {
    using type = std::span<I* const>;
};
template <class I>
struct HandedImpl<optional<all<I>>> {
    using type = std::span<I* const>;
};
template <class E>
using Handed = typename HandedImpl<E>::type;

template <class T, class... Es>
inline constexpr bool declaresRequired = ((std::is_same_v<Es, T>) || ...);
template <class T, class... Es>
inline constexpr bool declaresOptional = ((std::is_same_v<Es, optional<T>>) || ...);
// Only after a static_assert has failed: never called.
template <class T>
T* unreachable() noexcept {
    return nullptr;
}

template <class I, class... Es>
inline constexpr bool declaresAll = ((std::is_same_v<Es, all<I>> || std::is_same_v<Es, optional<all<I>>>) || ...);

}  // namespace detail

/// `using dependencies = keel::uses<...>;` and the constructor `C(dependencies d)`: the declaration
/// is the parameter. Entries: T, keel::optional<T>, keel::all<I>, keel::optional<keel::all<I>>.
template <class... Entries>
class uses {
public:
    /// From each entry's value, in order: T&, T* (optional), std::span<I* const> (all). Tests pass fakes.
    uses(detail::Handed<Entries>... entries) noexcept : entries_(entries...) {}

    /// A required dependency.
    template <class T>
    T& get() const noexcept {
        if constexpr (detail::declaresRequired<T, Entries...>) {
            return std::get<detail::indexIn<T, Entries...>>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<T, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresOptional<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::optional<T>; use find<T>(), which may return nullptr");
            } else if constexpr (detail::declaresAll<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::all<T> (or keel::optional<keel::all<T>>); use all<T>()");
            } else {
                static_assert(detail::alwaysFalse<T>, "keel: get<T>() requires T in this class's keel::uses<...>");
            }
            return *detail::unreachable<T>();
        }
    }

    /// An optional dependency, or nullptr if it isn't built.
    template <class T>
    T* find() const noexcept {
        if constexpr (detail::declaresOptional<T, Entries...>) {
            return std::get<detail::indexIn<optional<T>, Entries...>>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<T, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresRequired<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is a required dependency; use get<T>(), which never returns nullptr");
            } else if constexpr (detail::declaresAll<T, Entries...>) {
                static_assert(detail::alwaysFalse<T>,
                              "keel: T is declared keel::all<T> (or keel::optional<keel::all<T>>); use all<T>()");
            } else {
                static_assert(detail::alwaysFalse<T>,
                              "keel: find<T>() requires keel::optional<T> in this class's keel::uses<...>");
            }
            return nullptr;
        }
    }

    /// Every provider of I that is built, in construction order.
    template <class I>
    std::span<I* const> all() const noexcept {
        if constexpr (detail::declaresAll<I, Entries...>) {
            return std::get<allIndex<I>()>(entries_);
        } else {
            if constexpr (detail::invalidEntryOn<I, Entries...>) {
                // the invalid entry is the one error
            } else if constexpr (detail::declaresRequired<I, Entries...>) {
                static_assert(detail::alwaysFalse<I>,
                              "keel: I is a required dependency (one provider); use get<I>(), or declare keel::all<I>");
            } else if constexpr (detail::declaresOptional<I, Entries...>) {
                static_assert(detail::alwaysFalse<I>,
                              "keel: I is declared keel::optional<I> (at most one provider); use find<I>(), or "
                              "declare keel::optional<keel::all<I>>");
            } else {
                static_assert(detail::alwaysFalse<I>,
                              "keel: all<I>() requires keel::all<I> or keel::optional<keel::all<I>> in this class's "
                              "keel::uses<...>");
            }
            return {};
        }
    }

private:
    template <class I>
    static constexpr std::size_t allIndex() noexcept {
        constexpr bool match[] = {false, (std::is_same_v<Entries, keel::all<I>> ||
                                          std::is_same_v<Entries, optional<keel::all<I>>>)...};
        std::size_t i = 0;
        while (i < sizeof...(Entries) && !match[i + 1]) ++i;
        return i;
    }

    std::tuple<detail::Handed<Entries>...> entries_;
};

/// The dependencies keel reads for C: C::dependencies, or a specialization deriving from keel::uses<...>
/// for a class that isn't written for keel (it is then constructed from the entries' values).
template <class C>
struct dependencies : uses<> {};
/// The ordering-only dependencies: C::ordering, or a specialization deriving from keel::after<...>.
template <class C>
struct ordering : after<> {};
/// The interfaces C provides: C::provides, or a specialization deriving from keel::implements<...>.
template <class C>
struct provides : implements<> {};
/// The stages C takes part in: C::lifecycle, or a specialization deriving from keel::stages<...>.
template <class C>
struct lifecycle : stages<> {};

namespace detail {

// A declaration of the wrong kind reads as Wrong<Expected>: the class lists nothing, and the
// mistake is reported once (WrongDeclaration).
template <template <class...> class Expected>
struct Wrong {};

template <template <class...> class K, class... Ts>
TypeList<Ts...> entriesOfBase(const K<Ts...>*);

// A nested alias must be K<...> itself.
template <template <class...> class K, class T>
constexpr auto declaredNestedAs() {
    if constexpr (isSpecializationOf<T, K>) {
        return std::type_identity<T>{};
    } else {
        return std::type_identity<Wrong<K>>{};
    }
}

template <template <class...> class K, class T>
constexpr auto declaredAs() {
    if constexpr (isSpecializationOf<T, K>) {
        return std::type_identity<T>{};
    } else if constexpr (requires { entriesOfBase<K>(static_cast<const T*>(nullptr)); }) {
        return std::type_identity<T>{};  // a specialization of the trait, deriving from K<...>
    } else {
        return std::type_identity<Wrong<K>>{};
    }
}

// Each declaration: the nested alias if the class has one, else the trait.
template <class C>
constexpr auto usesDeclarationOf() {
    if constexpr (requires { typename C::dependencies; }) {
        return declaredNestedAs<uses, typename C::dependencies>();
    } else {
        return declaredAs<uses, keel::dependencies<C>>();
    }
}
template <class C>
constexpr auto orderingDeclarationOf() {
    if constexpr (requires { typename C::ordering; }) {
        return declaredNestedAs<after, typename C::ordering>();
    } else {
        return declaredAs<after, keel::ordering<C>>();
    }
}
template <class C>
constexpr auto providesDeclarationOf() {
    if constexpr (requires { typename C::provides; }) {
        return declaredNestedAs<implements, typename C::provides>();
    } else {
        return declaredAs<implements, keel::provides<C>>();
    }
}
template <class C>
constexpr auto lifecycleDeclarationOf() {
    if constexpr (requires { typename C::lifecycle; }) {
        return declaredNestedAs<stages, typename C::lifecycle>();
    } else {
        return declaredAs<stages, keel::lifecycle<C>>();
    }
}

template <template <class...> class K, class D>
struct EntriesOfDeclaration {
    using type = decltype(entriesOfBase<K>(static_cast<const D*>(nullptr)));
};
template <template <class...> class K>
struct EntriesOfDeclaration<K, Wrong<K>> {
    using type = TypeList<>;
};

template <class List>
struct AsOrdering;
template <class... Es>
struct AsOrdering<TypeList<Es...>> {
    using type = TypeList<After<Es>...>;
};

template <class T>
inline constexpr bool isBootEntry = false;
template <class... Cs>
inline constexpr bool isBootEntry<boot<Cs...>> = true;

template <class T>
inline constexpr bool isExternalEntry = false;
template <class T>
inline constexpr bool isExternalEntry<external<T>> = true;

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
TypeList<Options...> optionsOfImpl(const choice<Options...>*);
template <class Ch>
using OptionsOf = decltype(optionsOfImpl(static_cast<const Ch*>(nullptr)));

// An option's components: itself, a bundle's (in order), or none for keel::none. A choice,
// keel::boot<...> or keel::external<T> as an option has none: it is InvalidOption.
template <class Option>
struct MembersImpl {
    using type = std::conditional_t<isChoice<Option> || isBootEntry<Option> || isExternalEntry<Option>, TypeList<>,
                                    TypeList<Option>>;
};
template <>
struct MembersImpl<none> {
    using type = TypeList<>;
};
template <class... Cs>
struct MembersImpl<bundle<Cs...>> {
    using type = typename ExpandBundles<bundle<Cs...>>::components;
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
struct BootMembers<boot<Cs...>> {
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
        if (member[o + 1] && o < 64) mask |= std::uint64_t{1} << o;
    }
    return mask;
}();

template <class Options>
inline constexpr std::size_t optionCount = 0;
template <class... Options>
inline constexpr std::size_t optionCount<TypeList<Options...>> = sizeof...(Options);

// Where each component is: external, in keel::boot<...>, in the main list, or in options of choices.
// An external counts as boot: it exists before any choice is made.
template <class Externals, class BootList, class MainList, class Choices>
struct Placement;
template <class... Xs, class... Bs, class... Ms, class... Chs>
struct Placement<TypeList<Xs...>, TypeList<Bs...>, TypeList<Ms...>, TypeList<Chs...>> {
    using Choices = TypeList<Chs...>;
    static constexpr std::size_t choiceCount = sizeof...(Chs);
    using Masks = std::array<std::uint64_t, choiceCount>;
    static constexpr std::array<std::size_t, choiceCount> optionCounts{optionCount<OptionsOf<Chs>>...};

    template <class C>
    static constexpr bool external = contains<C, TypeList<Xs...>>;
    template <class C>
    static constexpr bool boot = external<C> || contains<C, TypeList<Bs...>>;
    template <class C>
    static constexpr bool always = boot<C> || contains<C, TypeList<Ms...>>;
    template <class C>
    static constexpr Masks masks{maskOf<C, OptionsOf<Chs>>...};
};

template <class... Entries>
struct ExternalsImpl {
    using type = TypeList<>;
};
template <class First, class... Rest>
struct ExternalsImpl<First, Rest...> : ExternalsImpl<Rest...> {};
template <class T, class... Rest>
struct ExternalsImpl<external<T>, Rest...> {
    using type = Concat<TypeList<T>, typename ExternalsImpl<Rest...>::type>;
};

template <class Entries>
struct Layout;
template <class... Entries>
struct Layout<TypeList<Entries...>> {
    using BootEntries = Concat<TypeList<>, std::conditional_t<isBootEntry<Entries>, TypeList<Entries>, TypeList<>>...>;
    using Choices = Concat<TypeList<>, std::conditional_t<isChoice<Entries>, TypeList<Entries>, TypeList<>>...>;
    using Externals = typename ExternalsImpl<Entries...>::type;
    using Main = Concat<TypeList<>, std::conditional_t<!isBootEntry<Entries> && !isChoice<Entries> &&
                                                           !isExternalEntry<Entries>,
                                                       TypeList<Entries>, TypeList<>>...>;
    using BootList = typename BootComponentsImpl<BootEntries>::type;
    using Listed = Concat<Externals, BootList, Main>;
    // Every component that may exist: the externals, keel::boot<...>'s, the main list's, then each
    // option member once.
    using Universe = AppendNew<Listed, typename ChoiceMembers<Choices>::type>;
    using Places = Placement<Externals, BootList, Main, Choices>;
};

// A class template, so that each C is read once.
template <class C>
struct ComponentInfo {
    using UsesDeclaration = typename decltype(usesDeclarationOf<C>())::type;
    using OrderingDeclaration = typename decltype(orderingDeclarationOf<C>())::type;
    using ProvidesDeclaration = typename decltype(providesDeclarationOf<C>())::type;
    using LifecycleDeclaration = typename decltype(lifecycleDeclarationOf<C>())::type;

    using Uses = typename EntriesOfDeclaration<uses, UsesDeclaration>::type;  // as written
    using Entries = Concat<Uses, typename AsOrdering<typename EntriesOfDeclaration<after, OrderingDeclaration>::type>::type>;
    using Provides = typename EntriesOfDeclaration<implements, ProvidesDeclaration>::type;
    using Stages = typename EntriesOfDeclaration<stages, LifecycleDeclaration>::type;

    // Only valid entries: an invalid one is InvalidDependency, even if listed twice.
    using Declared = typename ValidTargetsOf<Entries>::type;
    // T, optional<T>, after<T>, all<T>, optional<all<T>> and after<all<T>> all name T: two are a duplicate.
    static constexpr bool uniqueEntries = UniqueList<Declared>::value;

    // Written for keel: declares something itself (a nested alias).
    static constexpr bool nestedDependencies = requires { typename C::dependencies; };
    static constexpr bool writtenForKeel =
        nestedDependencies || requires { typename C::ordering; } || requires { typename C::provides; };
    static constexpr bool nestedLifecycle = requires { typename C::lifecycle; };
};
template <class C>
using EntriesOf = typename ComponentInfo<C>::Entries;
template <class C>
using UsesOf = typename ComponentInfo<C>::Uses;
template <class C>
using ProvidesOf = typename ComponentInfo<C>::Provides;
template <class C>
using StagesOf = typename ComponentInfo<C>::Stages;
template <class C>
inline constexpr bool uniqueEntriesOf = ComponentInfo<C>::uniqueEntries;

// The pointer conversion checks access and ambiguity, and is false for an incomplete I.
template <class C, class I>
constexpr bool convertsTo() {
    if constexpr (couldBeComponent<I>) {
        return std::is_convertible_v<C*, I*>;
    } else {
        return false;
    }
}

// A complete class type keel can hold (not one of keel's markers).
template <class T>
constexpr bool isComponentTypeImpl() {
    if constexpr (couldBeComponent<T> && !isBundle<T>) {
        return requires { sizeof(T); };
    } else {
        return false;
    }
}
template <class T>
inline constexpr bool isComponentType = isComponentTypeImpl<T>();

// A declaration C has but keel can't read (private or protected, the default in a class): in a
// class deriving from C and from one that declares all four, the name is ambiguous.
struct DeclaresAll {
    using dependencies = void;
    using ordering = void;
    using provides = void;
    using lifecycle = void;
};
template <class C>
struct Probe : C, DeclaresAll {};
template <class C>
constexpr bool hiddenDeclarationImpl() {
    if constexpr (std::is_class_v<C> && !std::is_final_v<C>) {
        return (!requires { typename Probe<C>::dependencies; } && !requires { typename C::dependencies; }) ||
               (!requires { typename Probe<C>::ordering; } && !requires { typename C::ordering; }) ||
               (!requires { typename Probe<C>::provides; } && !requires { typename C::provides; }) ||
               (!requires { typename Probe<C>::lifecycle; } && !requires { typename C::lifecycle; });
    } else {
        return false;
    }
}
template <class C>
inline constexpr bool hiddenDeclaration = hiddenDeclarationImpl<C>();

// How keel constructs C.
enum class Construction : unsigned char { fromDependencies, fromValues, byDefault };
template <class C>
inline constexpr Construction constructionOf =
    ComponentInfo<C>::nestedDependencies
        ? Construction::fromDependencies
        : (std::is_same_v<UsesOf<C>, TypeList<>> ? Construction::byDefault : Construction::fromValues);

template <class C, class Uses>
struct ConstructibleImpl;
template <class C, class... Es>
struct ConstructibleImpl<C, TypeList<Es...>> {
    static constexpr bool value = [] {
        if constexpr (constructionOf<C> == Construction::fromDependencies) {
            return std::is_constructible_v<C, uses<Es...>>;
        } else if constexpr (constructionOf<C> == Construction::fromValues) {
            return std::is_constructible_v<C, Handed<Es>...>;
        } else {
            return std::is_default_constructible_v<C>;
        }
    }();
};
template <class C>
inline constexpr bool constructible = ConstructibleImpl<C, UsesOf<C>>::value;

template <class Uses>
inline constexpr bool orderingInUses = false;
template <class... Es>
inline constexpr bool orderingInUses<TypeList<Es...>> = (isSpecializationOf<Es, after> || ...);

template <class C>
inline constexpr bool declarationsWellFormed = !orderingInUses<UsesOf<C>> &&
    !std::is_same_v<typename ComponentInfo<C>::UsesDeclaration, Wrong<uses>> &&
    !std::is_same_v<typename ComponentInfo<C>::OrderingDeclaration, Wrong<after>> &&
    !std::is_same_v<typename ComponentInfo<C>::ProvidesDeclaration, Wrong<implements>> &&
    !std::is_same_v<typename ComponentInfo<C>::LifecycleDeclaration, Wrong<stages>>;

// The first interface C lists in keel::implements<...> without deriving from it publicly, else void.
template <class C, class Provided>
struct FirstNotDerivedImpl;
template <class C, class... Is>
struct FirstNotDerivedImpl<C, TypeList<Is...>> {
    using type = FirstOr<Concat<TypeList<>, std::conditional_t<convertsTo<C, Is>(), TypeList<>, TypeList<Is>>...>, void>;
};
template <class C>
using FirstNotDerived = typename FirstNotDerivedImpl<C, ProvidesOf<C>>::type;

template <class C>
constexpr bool componentImpl() {
    if constexpr (isComponentType<C>) {
        return !std::is_abstract_v<C> && !hiddenDeclaration<C> && std::is_nothrow_destructible_v<C> &&
               declarationsWellFormed<C> &&
               std::is_void_v<FirstNotDerived<C>> && constructible<C>;
    } else {
        return false;
    }
}

}  // namespace detail

/// A class keel can construct on its own terms: declarations of the right kinds, deriving from what
/// it implements, a constructor matching its dependencies, a noexcept destructor. Whether its dependencies exist is the composition's check.
template <class C>
concept component = detail::componentImpl<C>();

namespace detail {

// A failure is instantiated only if it is the mistake: one mistake, one error. compose<...>
// instantiates the analysis's list of outcomes (Report), isValid<...> tests that each is Passed
// (allPassed), so the two can't disagree. Each failure asserts fixed<itself>, false and read only
// when the check fails.
struct Passed {};
template <class Outcome>
inline constexpr bool isPassed = std::is_same_v<Outcome, Passed>;
template <class Failure>
inline constexpr bool fixed = false;

template <class... Outcomes>
inline constexpr std::size_t failureCount = [] {  // a loop: Clang caps folds at 256 operands
    constexpr bool passed[] = {true, isPassed<Outcomes>...};
    std::size_t n = 0;
    for (bool p : passed) n += p ? 0 : 1;
    return n;
}();
template <class Outcomes>
inline constexpr bool allPassed = false;
template <class... Outcomes>
inline constexpr bool allPassed<TypeList<Outcomes...>> = failureCount<Outcomes...> == 0;

// Each failure is the base of its own slot, so a repeated one is no duplicate base.
template <std::size_t I, class Failure>
struct Reported : Failure {};
template <class Failures, class Indices>
struct ReportAll;
template <class... Failures, std::size_t... Is>
struct ReportAll<TypeList<Failures...>, std::index_sequence<Is...>> : Reported<Is, Failures>... {};

// Only the failures, picked without recursion, so the notes name the mistakes, not every Passed.
template <class... Outcomes>
inline constexpr auto failureIndices = [] {
    constexpr bool passed[] = {true, isPassed<Outcomes>...};  // passed[i + 1] is Outcomes[i]
    std::array<std::size_t, failureCount<Outcomes...>> out{};
    std::size_t n = 0;
    for (std::size_t i = 1; i < std::size(passed); ++i) {
        if (!passed[i]) out[n++] = i - 1;
    }
    return out;
}();
template <class Outcomes, class Indices = void>
struct FailuresOf;
template <class... Outcomes>
struct FailuresOf<TypeList<Outcomes...>, void>
    : FailuresOf<TypeList<Outcomes...>, std::make_index_sequence<failureCount<Outcomes...>>> {};
template <class... Outcomes, std::size_t... Is>
struct FailuresOf<TypeList<Outcomes...>, std::index_sequence<Is...>> {
    using type = TypeList<std::tuple_element_t<failureIndices<Outcomes...>[Is], std::tuple<Outcomes...>>...>;
};
template <class Failures>
struct ReportOf;
template <class... Failures>
struct ReportOf<TypeList<Failures...>> {
    using type = ReportAll<TypeList<Failures...>, std::index_sequence_for<Failures...>>;
};
// What compose<...> instantiates: an alias, so the helpers above don't appear in the notes.
template <class Outcomes>
using Report = typename ReportOf<typename FailuresOf<Outcomes>::type>::type;

// Carried as a type: returning the failure by value would instantiate it.
template <class Result>
using Outcome = std::type_identity<Result>;

template <class Component>
struct DuplicateDependency {
    static_assert(fixed<DuplicateDependency>,
                  "keel: the Component in DuplicateDependency<Component> lists a dependency twice across its "
                  "keel::uses<...> and keel::after<...> (T, keel::optional<T>, keel::all<T>, "
                  "keel::optional<keel::all<T>>, and T or keel::all<T> in keel::after<...>, count as the same)");
};

template <class Component, class Expected>
struct WrongDeclaration {
    static_assert(fixed<WrongDeclaration>,
                  "keel: the Component in WrongDeclaration<Component, Expected> declares one of its aliases with "
                  "the wrong kind; Expected is the kind it needs (shown empty, as keel::uses<>): `using "
                  "dependencies` takes keel::uses<...>, `using ordering` keel::after<...>, `using provides` "
                  "keel::implements<...>, `using lifecycle` keel::stages<...>. A specialization of "
                  "keel::dependencies<C> (ordering, provides, lifecycle) derives from that kind");
};

template <class Component>
struct PrivateDeclaration {
    static_assert(fixed<PrivateDeclaration>,
                  "keel: the Component in PrivateDeclaration<Component> declares dependencies, ordering, provides "
                  "or lifecycle where keel can't read it: private or protected (the default in a class). Declare "
                  "them under public:");
};

template <class Component, class Dependencies>
struct ConstructorMismatch {
    static_assert(fixed<ConstructorMismatch>,
                  "keel: the Component in ConstructorMismatch<Component, Dependencies> can't be constructed the "
                  "way keel constructs it: a class with `using dependencies = keel::uses<...>` needs a public "
                  "constructor taking it, `explicit C(dependencies d)`; a class whose dependencies are declared "
                  "from outside (keel::dependencies<C> specialized) needs one taking each entry in order (T&, "
                  "T* for keel::optional<T>, std::span<I* const> for keel::all<I>); any other class needs a public "
                  "default constructor");
};

template <class Expected, class Given>
struct ExternalsMismatch {
    static_assert(fixed<ExternalsMismatch>,
                  "keel: an app's constructor takes the composition's keel::external<T> objects, in the order "
                  "listed, as non-const lvalues, and nothing else: ExternalsMismatch<TypeList<Expected...>, "
                  "TypeList<Given...>> shows what the composition lists and what was passed");
};

template <class Component>
struct ThrowingDestructor {
    static_assert(fixed<ThrowingDestructor>,
                  "keel: the Component in ThrowingDestructor<Component> has a destructor that may throw "
                  "(noexcept(false)): keel destroys components during unwinding, so a destructor must not throw");
};

template <class Stage, class Components>
struct StageNotInApp {
    static_assert(fixed<StageNotInApp>,
                  "keel: the Components in StageNotInApp<Stage, TypeList<Components...>> take part in Stage (their "
                  "`using lifecycle = keel::stages<...>`), and the app's lifecycle (its second template argument, "
                  "keel::stages<keel::start_stop> by default) doesn't have Stage. Add Stage to the app's "
                  "keel::stages<...>, or remove it from the components' lifecycles");
};

template <class Component, class Stage>
struct CannotDoStage {
    static_assert(fixed<CannotDoStage>,
                  "keel: the Component in CannotDoStage<Component, Stage> takes part in Stage, and Stage::up(c) or "
                  "Stage::down(c) doesn't compile for it, or down isn't noexcept (keel::start_stop needs "
                  "`void start()` and `void stop() noexcept`)");
};

template <class Component, class Stage>
struct UndeclaredLifecycle {
    static_assert(fixed<UndeclaredLifecycle>,
                  "keel: the Component in UndeclaredLifecycle<Component, Stage> is written for keel (it declares "
                  "dependencies, ordering or provides) and could do Stage, one of the app's stages (it has "
                  "start() and stop(), say), but declares no lifecycle, so keel would never call them. Declare "
                  "`using lifecycle = keel::stages<Stage>;`, or `keel::stages<>` if they aren't for keel");
};

template <class Component>
struct OwnThreadNotComposed {
    static_assert(fixed<OwnThreadNotComposed>,
                  "keel: keel::own_thread<...> lists the Component in OwnThreadNotComposed<Component>, which is not "
                  "a component of the composition");
};

template <class Component, class Dependency>
struct MissingDependency {
    static_assert(fixed<MissingDependency>,
                  "keel: missing dependency: the Component in MissingDependency<Component, Dependency> needs "
                  "Dependency, and no component of the composition is or provides it.");
};

template <class Component, class Interface, class Providers>
struct AmbiguousDependency {
    static_assert(fixed<AmbiguousDependency>,
                  "keel: ambiguous dependency: the Component in AmbiguousDependency<Component, Interface, "
                  "TypeList<Providers...>> needs one Interface (as Interface, keel::optional<Interface> or in "
                  "keel::after<...>), and each of the Providers is or provides it. Compose only one of them, "
                  "depend on the one you want by its own type, depend on keel::all<Interface> to use all of them "
                  "(keel::after<keel::all<Interface>> to come after all of them), or let configuration choose: "
                  "make them options of one keel::choice<...>, so that exactly one is built.");
};

template <class Component, class Interface>
struct MissingProvider {
    static_assert(fixed<MissingProvider>,
                  "keel: the Component in MissingProvider<Component, Interface> uses keel::all<Interface>, which "
                  "needs at least one provider, and no component of the composition is or provides Interface. "
                  "Compose one, or use keel::optional<keel::all<Interface>> if none is fine.");
};

template <class Component, class T, class Choice>
struct NotInEveryRun {
    static_assert(fixed<NotInEveryRun>,
                  "keel: the Component in NotInEveryRun<Component, T, Choice> requires T (for keel::all<T>, at "
                  "least one provider), and T, or every provider of it, is in options of Choice that may not be "
                  "picked when Component is there. Use keel::optional<T> (keel::optional<keel::all<T>>) and "
                  "handle nullptr (none), put T or a provider of it in every option of Choice, or list it in the "
                  "main list. A component inside an option may require what the same option brings.");
};

template <class Component, class T>
struct BootDependsOnMain {
    static_assert(fixed<BootDependsOnMain>,
                  "keel: the Component in BootDependsOnMain<Component, T> is in keel::boot<...>, which comes up "
                  "before anything else, and depends on T, which is (or is provided by) a component outside "
                  "keel::boot<...>. Move T into keel::boot<...> too, if a choice needs it, or move Component out.");
};

template <class Component>
struct BootNotNeeded {
    static_assert(fixed<BootNotNeeded>,
                  "keel: the Component in BootNotNeeded<Component> is in keel::boot<...>, but no keel::choice's "
                  "choose() reads it, directly or through its dependencies. keel::boot<...> holds what the choices "
                  "need, and only that: move Component to the main list.");
};

template <class... None>
struct BootListedTwice {
    static_assert(fixed<BootListedTwice>,
                  "keel: keel::boot<...> is listed more than once; list every boot component in one keel::boot<...>");
};

template <class Choice>
struct BadChoose {
    static_assert(fixed<BadChoose>,
                  "keel: the Choice in BadChoose<Choice> needs one function `static selection choose(const T&...)`: "
                  "static, not a template, not overloaded, returning selection (made by select<Option>()), each "
                  "parameter a const reference to a component of keel::boot<...> or an external (or an interface "
                  "one of them provides).");
};

template <class Choice, class T>
struct ChooseReadsOutsideBoot {
    static_assert(fixed<ChooseReadsOutsideBoot>,
                  "keel: the choose() of the Choice in ChooseReadsOutsideBoot<Choice, T> takes T, and T is not one "
                  "component of keel::boot<...> or an external (nor provided by exactly one). Choices are made once "
                  "keel::boot<...> is up, before anything else is built: list T (or its provider) in keel::boot<...>.");
};

template <class Choice, class Option>
struct InvalidOption {
    static_assert(fixed<InvalidOption>,
                  "keel: the Option in InvalidOption<Choice, Option> can't be an option of Choice: an option is a "
                  "component, a keel::bundle<...> of components, or keel::none, and each is listed once. A "
                  "keel::choice, keel::boot<...> or keel::external<T> can't be an option.");
};

template <class Choice, class Component>
struct ListedAndOption {
    static_assert(fixed<ListedAndOption>,
                  "keel: the Component in ListedAndOption<Choice, Component> is in an option of Choice and also in "
                  "the main list or keel::boot<...>, where it is always built. Keep one: in the option if it should "
                  "exist only when the option is picked.");
};

template <class Component, class T, class Derived>
struct UndeclaredProvider {
    static_assert(fixed<UndeclaredProvider>,
                  "keel: the Component in UndeclaredProvider<Component, T, Derived> depends on T (as T, "
                  "keel::optional<T>, keel::all<T>, in keel::after<...>, ...), and Derived derives from T without "
                  "providing it: keel matches exact types, so Derived isn't used as a T. Declare it in Derived, "
                  "`using provides = keel::implements<T>;`; or depend on Derived.");
};

template <class Component, class Interface>
struct NotDerivedFromInterface {
    static_assert(fixed<NotDerivedFromInterface>,
                  "keel: the Component in NotDerivedFromInterface<Component, Interface> lists Interface in its "
                  "keel::implements<...> but doesn't derive from Interface publicly and unambiguously (or "
                  "Interface isn't defined at this point)");
};

// One error per mistaken provider of one interface.
template <class... Failures>
struct ProviderFailures : Failures... {};

template <class Component, class Entry>
struct InvalidDependency {
    static_assert(fixed<InvalidDependency>,
                  "keel: the Component in InvalidDependency<Component, Entry> lists Entry in its keel::uses<...> "
                  "or keel::after<...>, and Entry isn't a dependency: a keel::bundle<...> (list its components), "
                  "keel::all<keel::optional<I>> (write keel::optional<keel::all<I>>), another keel declaration "
                  "(keel::implements<...>, keel::stages<...>, ...), or a type no dependency can name (T in T, "
                  "keel::optional<T> and keel::all<T> must be a class type, not a reference, not const/volatile)");
};

template <class Component, class Ordering>
struct OrderingInUses {
    static_assert(fixed<OrderingInUses>,
                  "keel: the Component in OrderingInUses<Component, Ordering> lists keel::after<...> in its "
                  "keel::uses<...>; ordering has its own declaration: `using ordering = keel::after<...>;`");
};

template <class Choice>
struct MisplacedChoice {
    static_assert(fixed<MisplacedChoice>,
                  "keel: the Choice in MisplacedChoice<Choice> is a keel::choice in a place keel doesn't make "
                  "choices: choices don't nest (no choice inside an option) and aren't boot components. List it "
                  "in the composition (or in a keel::bundle<...> listed there), and derive from keel::choice "
                  "publicly");
};

template <class Choice>
struct EmptyChoice {
    static_assert(fixed<EmptyChoice>,
                  "keel: the Choice in EmptyChoice<Choice> has no options; list at least one (keel::none for "
                  "nothing)");
};

template <class Choice>
struct TooManyOptions {
    static_assert(fixed<TooManyOptions>, "keel: the Choice in TooManyOptions<Choice> has more than 64 options");
};

template <class Stage>
struct DuplicateStage {
    static_assert(fixed<DuplicateStage>,
                  "keel: the app's keel::stages<...> lists the Stage in DuplicateStage<Stage> more than once");
};

template <class Stage>
struct NotAStage {
    static_assert(fixed<NotAStage>,
                  "keel: the Stage in NotAStage<Stage> is in the app's keel::stages<...> but isn't a stage: a "
                  "stage is a class with `static constexpr std::string_view name`, and static up(c) and "
                  "noexcept down(c) for the components that take part");
};

template <class... None>
struct TooManyStages {
    static_assert(fixed<TooManyStages>, "keel: an app has at most 64 stages");
};

template <class Bundle>
struct DuplicateBundle {
    static_assert(fixed<DuplicateBundle>,
                  "keel: the Bundle in DuplicateBundle<Bundle> is reached more than once in the composition (listed "
                  "twice, or also inside another bundle). List it once.");
};

template <class Cycle>
struct DependencyCycle {
    static_assert(fixed<DependencyCycle>,
                  "keel: dependency cycle among the components in DependencyCycle<TypeList<...>>");
};

template <class T>
struct NotAComponent {
    static_assert(fixed<NotAComponent>,
                  "keel: the T in NotAComponent<T> is in the composition but isn't a class keel can construct: "
                  "not a class, not defined at this point, or one of keel's own markers (keel::external<T> "
                  "belongs in the composition's top-level list, not in keel::boot<...> or a keel::bundle<...>). "
                  "A keel::bundle<...> is expanded only when listed as is, not through a class derived from it");
};

template <class T>
struct DuplicateComponent {
    static_assert(fixed<DuplicateComponent>,
                  "keel: the T in DuplicateComponent<T> is listed more than once in the composition (counting the "
                  "components of each keel::bundle<...>: two bundles may both contain T)");
};

template <class T>
struct AbstractComponent {
    static_assert(fixed<AbstractComponent>,
                  "keel: the T in AbstractComponent<T> is abstract: compose concrete components.");
};

// A template only so that the assertion is dependent.
template <class... None>
struct EmptyComposition {
    static_assert(fixed<EmptyComposition>, "keel: a composition needs at least one component");
};

// Converts to anything and supports the usual operators, so the mistake in fn is the only
// error, e.g. in `return app.run(...);`. Never defined.
struct RunMistake {
    template <class T>
    operator T() const;

#define KEEL_RUN_MISTAKE_OPERATOR(op)                         \
    template <class T>                                        \
    friend RunMistake operator op(const RunMistake&, const T&); \
    template <class T>                                        \
    friend RunMistake operator op(const T&, const RunMistake&);
    KEEL_RUN_MISTAKE_OPERATOR(==)
    KEEL_RUN_MISTAKE_OPERATOR(!=)
    KEEL_RUN_MISTAKE_OPERATOR(<)
    KEEL_RUN_MISTAKE_OPERATOR(>)
    KEEL_RUN_MISTAKE_OPERATOR(<=)
    KEEL_RUN_MISTAKE_OPERATOR(>=)
    KEEL_RUN_MISTAKE_OPERATOR(+)
    KEEL_RUN_MISTAKE_OPERATOR(-)
    KEEL_RUN_MISTAKE_OPERATOR(*)
    KEEL_RUN_MISTAKE_OPERATOR(/)
    KEEL_RUN_MISTAKE_OPERATOR(%)
#undef KEEL_RUN_MISTAKE_OPERATOR
};

template <class T>
struct NotInApp {
    static_assert(fixed<NotInApp>,
                  "keel: get<T>() / find<T>(): the T in NotInApp<T> is neither a component of this app nor provided "
                  "by one. keel matches exact types: a component that derives from T must also declare it, "
                  "`using provides = keel::implements<T>;`");
};
template <class Interface, class Providers>
struct AmbiguousInterface {
    static_assert(fixed<AmbiguousInterface>,
                  "keel: get<I>() / find<I>(): each of the Providers in AmbiguousInterface<I, TypeList<Providers...>> "
                  "provides I: get a specific one by its own type (if I itself is one of them, compose only one), "
                  "or make them options of one keel::choice<...>");
};

template <class C, class MemberFunction>
struct RunTargetNotComposed : RunMistake {
    static_assert(fixed<RunTargetNotComposed>,
                  "keel: run(&C::f) calls f on the component C (or on the one component that provides C), and "
                  "the C in RunTargetNotComposed<C, F> is neither a component of this app nor provided by one. "
                  "keel matches exact types, and a member function inherited from a base class names the base: "
                  "declare it, `using provides = keel::implements<Base>;`, or call it from a lambda");
};
template <class Interface, class Providers>
struct RunTargetAmbiguous : RunMistake {
    static_assert(fixed<RunTargetAmbiguous>,
                  "keel: run(&I::f) calls f on the one component that provides I, and each of the Providers in "
                  "RunTargetAmbiguous<I, TypeList<Providers...>> provides it: call it from a lambda on the one "
                  "you want, or make them options of one keel::choice<...>");
};
// As a base, the composition mistake run(&C::f) runs into is reported once with the others.
template <class Mistake>
struct RunTargetMistake : RunMistake, Mistake {};
template <class C, class Choice>
struct RunTargetNotInEveryRun : RunMistake {
    static_assert(fixed<RunTargetNotInEveryRun>,
                  "keel: run(&C::f) calls f on the one component that is or provides C, and the C in "
                  "RunTargetNotInEveryRun<C, Choice> is only in options of Choice that may not be picked. Call it "
                  "from a lambda that looks it up first (app.find<C>() returns nullptr when it isn't built), or "
                  "run a member function of a component that is always there.");
};
template <class MemberFunction>
struct RunTargetNotCallable : RunMistake {
    static_assert(fixed<RunTargetNotCallable>,
                  "keel: run(&C::f) calls f on the component (an lvalue C&) with no arguments, and the F in "
                  "RunTargetNotCallable<F> can't be called that way");
};
template <class Fn>
struct RunNotCallable : RunMistake {
    static_assert(fixed<RunNotCallable>,
                  "keel: run(fn) needs fn callable with no arguments or with the app (app&), or a member function "
                  "of a component (&C::f); the Fn in RunNotCallable<Fn> is neither");
};
template <class T>
struct NotAnApp : RunMistake {
    static_assert(fixed<NotAnApp>,
                  "keel: keel::run<AppType>(...) needs a keel::app<...>; the T in NotAnApp<T> isn't one");
};

// graph[i][j]: component i depends on component j.
template <std::size_t N>
using Graph = std::array<std::array<bool, N>, N>;

template <std::size_t N>
struct TopologicalOrder {
    std::array<std::size_t, N> index{};  // index[k]: the component placed k-th
    std::array<bool, N> placed{};
    std::size_t count = 0;  // < N if some components wait on each other (a cycle)
};

// Kahn's algorithm, always placing the earliest ready component, so independent components
// keep the composition's order; a ready component of `first` goes before any other. Two passes
// over the matrix in all (counting, then one column per placement), and a cursor per tier that
// moves back only to a newly ready component: within Clang's default constexpr steps up to a few
// hundred components.
template <std::size_t N>
constexpr TopologicalOrder<N> topologicalOrder(const Graph<N>& graph, const std::array<bool, N>& first) {
    TopologicalOrder<N> o;
    std::size_t waitingFor[N + 1] = {};  // dependencies not placed yet (plain arrays: fewer steps)
    bool placed[N + 1] = {};
    for (std::size_t i = 0; i < N; ++i) {
        const bool* row = graph[i].data();
        std::size_t n = 0;
        for (std::size_t j = 0; j < N; ++j) n += row[j] ? 1 : 0;
        waitingFor[i] = n;
    }
    std::size_t cursor[2] = {0, 0};  // [0]: tier `first`, [1]: everything
    while (o.count < N) {
        std::size_t next = N;
        for (std::size_t& i = cursor[0]; i < N; ++i) {
            if (first[i] && !placed[i] && waitingFor[i] == 0) {
                next = i;
                break;
            }
        }
        if (next == N) {
            for (std::size_t& i = cursor[1]; i < N; ++i) {
                if (!placed[i] && waitingFor[i] == 0) {
                    next = i;
                    break;
                }
            }
        }
        if (next == N) break;  // the rest wait on each other
        placed[next] = true;
        o.placed[next] = true;
        o.index[o.count++] = next;
        for (std::size_t i = 0; i < N; ++i) {
            if (!graph[i].data()[next] || --waitingFor[i] != 0) continue;
            if (first[i] && i < cursor[0]) cursor[0] = i;
            if (i < cursor[1]) cursor[1] = i;
        }
    }
    return o;
}

// Iterative depth-first searches, forward or backward; each row is scanned once overall: O(N²).
template <std::size_t N>
struct CycleSearch {
    constexpr CycleSearch(const Graph<N>& g, const std::array<bool, N>& p, bool f) : graph(g), placed(p), forward(f) {}

    const Graph<N>& graph;
    const std::array<bool, N>& placed;
    bool forward;
    std::array<std::size_t, N> mark{};  // the search that reached it, from 1; 0: none yet
    std::array<std::size_t, N> finished{};
    std::size_t finishedCount = 0;
    std::size_t searches = 0;

    constexpr bool edge(std::size_t from, std::size_t to) const {
        return forward ? graph[from][to] : graph[to][from];
    }
    constexpr void search(std::size_t root) {
        std::array<std::size_t, N> next{};  // the next column to scan in each row
        std::array<std::size_t, N> stack{};
        std::size_t depth = 0;
        stack[depth++] = root;
        mark[root] = ++searches;
        while (depth > 0) {
            const std::size_t v = stack[depth - 1];
            std::size_t& j = next[v];
            while (j < N && (placed[j] || mark[j] != 0 || !edge(v, j))) ++j;
            if (j < N) {
                mark[j] = searches;
                stack[depth++] = j;
            } else {
                finished[finishedCount++] = v;
                --depth;
            }
        }
    }
};

// Kosaraju's algorithm, O(N²): unplaced components in an SCC of two or more, or self-dependent.
// Components that only depend on a cycle are left out. Only evaluated when there is a cycle.
template <std::size_t N>
constexpr std::array<bool, N> componentsOnCycles(const Graph<N>& graph, const std::array<bool, N>& placed) {
    CycleSearch<N> first(graph, placed, true);
    for (std::size_t i = 0; i < N; ++i) {
        if (!placed[i] && first.mark[i] == 0) first.search(i);
    }
    // Backward searches, latest finished first; each reaches exactly one SCC.
    CycleSearch<N> second(graph, placed, false);
    for (std::size_t k = first.finishedCount; k-- > 0;) {
        if (second.mark[first.finished[k]] == 0) second.search(first.finished[k]);
    }
    std::array<std::size_t, N + 1> size{};
    for (std::size_t i = 0; i < N; ++i) ++size[second.mark[i]];  // mark 0: placed
    std::array<bool, N> out{};
    for (std::size_t i = 0; i < N; ++i) out[i] = !placed[i] && (size[second.mark[i]] > 1 || graph[i][i]);
    return out;
}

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

// Room for one C, which may never be constructed (a keel::choice option that isn't picked), and
// Extra: what keel owns on C's behalf (the arrays behind its keel::all<I> spans).
template <class C, class Extra>
class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    ~Slot() { destroy(); }

    // make() returns a C: guaranteed elision constructs it in place, no move.
    template <class Make>
    void build(Make&& make) {
        ::new (static_cast<void*>(bytes_)) C(std::forward<Make>(make)());
        built_ = true;
    }
    void destroy() noexcept {
        if (!built_) return;
        built_ = false;
        get().~C();
    }
    bool built() const noexcept { return built_; }
    C& get() noexcept { return *std::launder(reinterpret_cast<C*>(bytes_)); }
    Extra& extra() noexcept { return extra_; }

private:
    alignas(C) unsigned char bytes_[sizeof(C)];
    bool built_ = false;
    Extra extra_{};
};

// A keel::external<T>: the caller's object.
template <class T>
class ExternalSlot {
public:
    void bind(T& object) noexcept { object_ = &object; }
    void destroy() noexcept {}
    bool built() const noexcept { return object_ != nullptr; }
    T& get() noexcept { return *object_; }

private:
    T* object_ = nullptr;
};

template <class... Slots>
struct Storage : Slots... {
    Storage() = default;
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;
    // In reverse order, before the slots' own destructors (which then do nothing).
    ~Storage() { destroyInReverse(static_cast<Slots&>(*this)...); }

private:
    static void destroyInReverse() noexcept {}
    template <class First, class... Rest>
    static void destroyInReverse(First& first, Rest&... rest) noexcept {
        destroyInReverse(rest...);
        first.destroy();
    }
};

// For keel's own tests only: called before each thread keel creates (to simulate a failure).
struct TestHooks {
    void (*beforeThread)() = nullptr;
};
inline TestHooks testHooks;

// The thread of one keel::own_thread component, kept from before its constructor until after its
// destructor. It runs one task at a time; the component's steps never overlap.
class Worker {
public:
    Worker() {
        if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
        thread_ = std::thread(&Worker::loop, this);  // no lambda: GCC 11 adds an error to a failed build
    }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    ~Worker() {
        {
            const std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_all();
        thread_.join();
    }

    // Runs task(arg) on the thread, after the tasks posted before it.
    void post(void (*task)(void*), void* arg) noexcept {
        {
            const std::lock_guard lock(mutex_);
            task_ = task;
            arg_ = arg;
            ++posted_;
        }
        changed_.notify_all();
    }
    // Until every task posted so far has finished.
    void wait() noexcept {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return done_ == posted_; });
    }
    // Runs fn() on the thread and waits for it; fn doesn't throw.
    template <class Fn>
    void call(Fn& fn) noexcept {
        post([](void* f) { (*static_cast<Fn*>(f))(); }, &fn);
        wait();
    }

private:
    void loop() {
        std::unique_lock lock(mutex_);
        for (;;) {
            changed_.wait(lock, [this] { return stopping_ || task_ != nullptr; });
            if (task_ == nullptr) return;  // stopping, nothing pending
            void (*task)(void*) = std::exchange(task_, nullptr);
            void* arg = arg_;
            lock.unlock();
            task(arg);  // doesn't throw
            lock.lock();
            ++done_;
            changed_.notify_all();
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    void (*task_)(void*) = nullptr;
    void* arg_ = nullptr;
    std::size_t posted_ = 0;
    std::size_t done_ = 0;
    bool stopping_ = false;
    std::thread thread_;  // last: started once the rest is ready
};

// Where a step runs: the calling thread, any thread of the pool (keel::parallel), or the
// component's own thread (keel::own_thread).
enum class Where : unsigned char { local, pool, pinned };

// What one phase runs: steps 0..size()-1, in construction order. Step i waits for the earlier
// steps j with waitsFor(i, j).
struct Steps {
    virtual std::size_t size() const noexcept = 0;
    virtual Where where(std::size_t i) const noexcept = 0;
    virtual Worker* worker(std::size_t i) const noexcept = 0;  // for Where::pinned
    virtual bool waitsFor(std::size_t i, std::size_t j) const noexcept = 0;
    virtual void run(std::size_t i) = 0;  // may throw

protected:
    ~Steps() = default;
};

// Runs one phase. Without threads: in order on the calling thread, stopping at the first throw.
// With threads (see docs/execution-policies.md): pinned steps on their workers, pool steps on helper threads
// and the calling thread, local steps on the calling thread. status_, error_ and failed_ only
// under mutex_. A step is marked done under mutex_ and starts only after reading its dependencies
// done under mutex_, so a dependency's step happens-before its dependents'. No deadlock: the
// graph is acyclic, and a waiting thread only waits for steps that some other thread can take.
class Schedule {
public:
    explicit Schedule(Steps& steps)
        : steps_(steps), size_(steps.size()), dependencies_(size_), status_(size_, Status::pending), tasks_(size_) {
        for (std::size_t i = 0; i < size_; ++i) {
            for (std::size_t j = 0; j < i; ++j) {
                if (steps_.waitsFor(i, j)) dependencies_[i].push_back(j);
            }
            tasks_[i] = Task{this, i};
        }
    }
    Schedule(const Schedule&) = delete;
    Schedule& operator=(const Schedule&) = delete;

    // Every thread is done with the phase when this returns or throws.
    void run() {
        std::size_t pool = 0;
        bool threads = false;
        for (std::size_t i = 0; i < size_; ++i) {
            const Where w = steps_.where(i);
            pool += w == Where::pool ? 1 : 0;
            threads = threads || w != Where::local;
        }
        if (!threads) {
            for (std::size_t i = 0; i < size_; ++i) steps_.run(i);
            return;
        }
        struct Finish {  // also when the calling thread throws (std::mutex::lock can)
            Schedule& s;
            int uncaught = std::uncaught_exceptions();
            ~Finish() { s.finishAll(std::uncaught_exceptions() > uncaught); }
        } finish{*this};
        for (std::size_t i = 0; i < size_; ++i) {
            if (steps_.where(i) != Where::pinned) continue;
            ++posted_;
            steps_.worker(i)->post(&Schedule::runPinned, &tasks_[i]);
        }
        startHelpers(pool);
        take(true);
    }

private:
    enum class Status : unsigned char { pending, running, done };
    struct Task {
        Schedule* schedule;
        std::size_t i;
    };

    // abandoning: the calling thread is leaving by an exception of its own; the others give up.
    void finishAll(bool abandoning) noexcept {
        if (abandoning) {
            const std::lock_guard lock(mutex_);
            failed_ = true;
        }
        changed_.notify_all();
        for (std::thread& t : helpers_) t.join();
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return finished_ == posted_; });
    }

    // One helper per pool step beyond the calling thread, up to the hardware's threads.
    void startHelpers(std::size_t pool) {
        const std::size_t hardware = std::max<std::size_t>(1, std::thread::hardware_concurrency());
        const std::size_t count = std::min(pool, hardware) > 0 ? std::min(pool, hardware) - 1 : 0;
        helpers_.reserve(count);
        for (std::size_t h = 0; h < count; ++h) {
            try {
                if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
                helpers_.emplace_back(&Schedule::takeAsHelper, this);  // no lambda: as in Worker
            } catch (...) {
                break;  // fewer helpers: the calling thread takes the rest
            }
        }
    }

    static void runPinned(void* arg) {
        const Task& task = *static_cast<Task*>(arg);
        Schedule& s = *task.schedule;
        bool go = false;
        {
            std::unique_lock lock(s.mutex_);
            s.changed_.wait(lock, [&] { return s.failed_ || s.ready(task.i); });
            go = !s.failed_;
            if (go) s.status_[task.i] = Status::running;
        }
        if (go) s.execute(task.i);
        const std::lock_guard lock(s.mutex_);  // held while notifying: the Schedule ends once it sees finished_
        ++s.finished_;
        s.changed_.notify_all();
    }

    void takeAsHelper() { take(false); }

    // The calling thread takes local and pool steps, a helper pool steps only.
    void take(bool calling) {
        for (;;) {
            std::size_t next = size_;
            {
                std::unique_lock lock(mutex_);
                bool more = false;
                changed_.wait(lock, [&] {
                    next = nextFor(calling, more);
                    return failed_ || next != size_ || !more;
                });
                if (failed_ || next == size_) return;
                status_[next] = Status::running;
            }
            execute(next);
        }
    }
    // With mutex_ held: the first ready step this thread may take, in construction order; more: one
    // is still pending.
    std::size_t nextFor(bool calling, bool& more) const {
        more = false;
        for (std::size_t i = 0; i < size_; ++i) {
            const Where w = steps_.where(i);
            if (w == Where::pinned || (w == Where::local && !calling) || status_[i] != Status::pending) continue;
            more = true;
            if (ready(i)) return i;
        }
        return size_;
    }

    void execute(std::size_t i) {
        std::exception_ptr error;
        try {
            steps_.run(i);
        } catch (...) {
            error = std::current_exception();
        }
        {
            const std::lock_guard lock(mutex_);
            if (error) {  // the status stays `running`
                if (i < errorAt_) {  // the first in construction order is rethrown
                    error_ = std::move(error);
                    errorAt_ = i;
                }
                failed_ = true;
            } else {
                status_[i] = Status::done;
            }
        }
        changed_.notify_all();
    }

    bool ready(std::size_t i) const {
        for (std::size_t j : dependencies_[i]) {
            if (status_[j] != Status::done) return false;
        }
        return true;
    }

public:
    // The first error in construction order, once run() has returned (every thread is done).
    void rethrow() {
        if (error_) std::rethrow_exception(std::exchange(error_, nullptr));
    }

private:
    Steps& steps_;
    const std::size_t size_;
    std::vector<std::vector<std::size_t>> dependencies_;  // constant: per step, earlier ones it waits for
    std::vector<std::thread> helpers_;                    // used by the calling thread only

    std::mutex mutex_;
    std::condition_variable changed_;  // notified after each step finishes
    std::vector<Status> status_;
    std::vector<Task> tasks_;
    std::exception_ptr error_;
    std::size_t errorAt_ = size_;
    std::size_t posted_ = 0;    // pinned steps posted (calling thread only)
    std::size_t finished_ = 0;  // pinned steps finished
    bool failed_ = false;
};

// Runs steps; throws the first error (in construction order) after every thread is done.
inline void runSteps(Steps& steps) {
    Schedule schedule(steps);
    schedule.run();
    schedule.rethrow();
}

}  // namespace detail

/// The components of an application and how they are grouped: components, keel::bundle<...>,
/// keel::boot<...>, keel::choice<...> types and keel::external<T>.
template <class... Entries>
struct composition;

template <class Composition, class Lifecycle, class Policy>
class app;

namespace detail {

template <class Expansion, class AppStages, class Policy>
class AppImpl;
struct StageAccess;

// Escapes s for a quoted DOT string (DOT reads \n, \l, \" as escapes).
inline void appendDotEscaped(std::string& out, std::string_view s) {
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
}

// The arrows of one entry of a component's list. Not a template, so a large app's to_dot()
// compiles one loop, not one per entry.
inline void appendDotEdges(std::string& out, std::size_t from, std::span<const bool> targets,
                           std::span<const TypeId> ids, TypeId target, std::string_view style,
                           std::string_view targetName) {
    for (std::size_t j = 0; j < targets.size(); ++j) {
        if (!targets[j]) continue;
        out += concat({"  n", std::to_string(from), " -> n", std::to_string(j)});
        std::string attributes(style);
        if (ids[j] != target) {
            attributes += attributes.empty() ? "label=\"" : ", label=\"";
            appendDotEscaped(attributes, targetName);
            attributes += '"';
        }
        out += attributes.empty() ? ";\n" : concat({" [", attributes, "];\n"});
    }
}

constexpr edge_kind edgeKindOf(Use use) noexcept {
    switch (use) {
        case Use::required:
            return edge_kind::required;
        case Use::optional:
            return edge_kind::optional;
        case Use::ordering:
            return edge_kind::after;
        case Use::all:
            return edge_kind::all;
        case Use::optionalAll:
            return edge_kind::optional_all;
        case Use::orderingAll:
            return edge_kind::after_all;
    }
    return edge_kind::required;
}

// The execution policy.
template <class Policy>
struct PolicyOf {
    static constexpr bool known = false;
    static constexpr bool pool = false;
    using Pinned = TypeList<>;
};
template <>
struct PolicyOf<sequential> {
    static constexpr bool known = true;
    static constexpr bool pool = false;
    using Pinned = TypeList<>;
};
template <class... Cs>
struct PolicyOf<own_thread<Cs...>> {
    static constexpr bool known = true;
    static constexpr bool pool = false;
    using Pinned = TypeList<Cs...>;
};
template <>
struct PolicyOf<parallel> {
    static constexpr bool known = true;
    static constexpr bool pool = true;
    using Pinned = TypeList<>;
};

template <class Pinned, class Universe>
struct PolicyOutcomes;
template <class... Ps, class Universe>
struct PolicyOutcomes<TypeList<Ps...>, Universe> {
    using type = TypeList<std::conditional_t<contains<Ps, Universe>, Passed, OwnThreadNotComposed<Ps>>...>;
};

// What keel owns on a component's behalf: an array per keel::all<I> entry, nothing for the others.
struct NoArray {};
template <class Info, class Entry>
struct ArrayForImpl {
    using type = NoArray;
};
template <class Info, class I>
struct ArrayForImpl<Info, all<I>> {
    using type = std::array<I*, Info::template providerCount<I>>;
};
template <class Info, class I>
struct ArrayForImpl<Info, optional<all<I>>> : ArrayForImpl<Info, all<I>> {};
template <class Info, class Uses>
struct ArraysOf;
template <class Info, class... Es>
struct ArraysOf<Info, TypeList<Es...>> {
    using type = std::tuple<typename ArrayForImpl<Info, Es>::type...>;
};

template <class Info, class Externals, class C>
struct SlotForImpl {
    using type = Slot<C, typename ArraysOf<Info, UsesOf<C>>::type>;
};
template <class Info, class Externals, class C>
    requires(contains<C, Externals>)
struct SlotForImpl<Info, Externals, C> {
    using type = ExternalSlot<C>;
};
template <class Info, class Externals, class Sorted>
struct StorageOf;
template <class Info, class Externals, class... Sorted>
struct StorageOf<Info, Externals, TypeList<Sorted...>> {
    using type = Storage<typename SlotForImpl<Info, Externals, Sorted>::type...>;
};

template <class List>
struct UsesFrom;
template <class... Es>
struct UsesFrom<TypeList<Es...>> {
    using type = uses<Es...>;
};

// Each failed check is one error.
template <class... Cs, class Repeated, class... Ss, class Policy>
class AppImpl<Expanded<TypeList<Cs...>, Repeated>, TypeList<Ss...>, Policy> {
    using Checks = Analysis<Expanded<TypeList<Cs...>, Repeated>, TypeList<Ss...>>;
    static constexpr bool wellFormed = Checks::wellFormed;
    using Info = typename Checks::Info;
    using Externals = typename Checks::Externals;
    using Sorted = typename Info::Sorted;
    using Pol = PolicyOf<Policy>;
    static_assert(Pol::known,
                  "keel: the third template argument of keel::app is an execution policy: keel::sequential, "
                  "keel::own_thread<...> or keel::parallel");
    using Outcomes =
        Concat<typename Checks::Outcomes, typename PolicyOutcomes<typename Pol::Pinned, typename Checks::Universe>::type>;
    static_assert(sizeof(Report<Outcomes>) > 0);

    // With choices, keel::boot<...> is constructed first, then the choices are made, then the rest.
    static constexpr bool staged = Info::choiceCount > 0;
    static constexpr std::size_t N = Info::size;
    static constexpr std::size_t stageCount = sizeof...(Ss);
    using Store = typename StorageOf<Info, Externals, Sorted>::type;

public:
    /// Constructs every component in dependency order; on a throw, destroys those constructed.
    /// Takes the composition's keel::external<T> objects, in order, by reference.
    template <class... Xs>
    explicit AppImpl(Xs&... externals) {
        checkExternals<Xs...>();
        constructAll(true, externals...);
    }
    /// The same, with every component on the calling thread, in construction order (to debug, e.g. a race).
    template <class... Xs>
    explicit AppImpl(disable_async, Xs&... externals) {
        checkExternals<Xs...>();
        constructAll(false, externals...);
    }

    AppImpl(const AppImpl&) = delete;
    AppImpl(AppImpl&&) = delete;
    AppImpl& operator=(const AppImpl&) = delete;
    AppImpl& operator=(AppImpl&&) = delete;

    /// Brings down every stage that is up, then destroys the components in reverse order.
    ~AppImpl() {
        downAll();
        destroyAll();
    }

    /// A component, or the one provider of an interface; keel::error if it isn't built.
    template <class T>
    T& get() {
        if (T* found = find<T>()) return *found;
        throw error(concat({"keel: get<", typeName<T>(), ">(): not part of this run (it is in an option that wasn't picked)"}));
    }

    /// A component, or the one provider of an interface, or nullptr if it isn't built.
    template <class T>
    T* find() {
        constexpr Resolution resolution = resolutionOf<T>();
        using Diagnosis = std::conditional_t<
            resolution == Resolution::broken, typename Info::template RootBroken<T>,
            std::conditional_t<resolution == Resolution::none, NotInApp<T>,
                               std::conditional_t<resolution == Resolution::ambiguous,
                                                  AmbiguousInterface<T, typename Info::template Providers<T>>,
                                                  Passed>>>;
        static_assert(sizeof(Diagnosis) > 0);
        if constexpr (resolution == Resolution::single || resolution == Resolution::partial) {
            return builtProvider<T>(std::make_index_sequence<Info::template providerCount<T>>{});
        } else {
            return nullptr;
        }
    }

    /// Component names in construction order, known at compile time (externals and every option included).
    static constexpr std::array<std::string_view, N> init_order() noexcept { return namesOf(Sorted{}); }

    /// How long each step took (construct, up, down, destroy), in the order they finished.
    std::span<const timing> timings() const noexcept { return timings_; }

    /// The dependency graph in Graphviz DOT format.
    std::string to_dot() const {
        std::string out = "digraph keel {\n  rankdir=LR;\n  node [shape=box];\n";
        std::vector<std::string> interfaces(N);  // per node: "\nprovides I", ...
        forEachReferred([&interfaces]<class T>() {
            dotInterfaces<T>(interfaces, std::make_index_sequence<Info::template providerCount<T>>{});
        });
        dotNodes(out, interfaces, std::make_index_sequence<N>{});
        dotEdges(out, std::make_index_sequence<N>{});
        return out + "}\n";
    }

protected:
    template <class Self, class Fn>
    static decltype(auto) runWith(Self& self, Fn&& fn) {
        AppImpl& impl = self;
        if (impl.ran_ || impl.level_ != 0) {
            throw error("keel: run() can be called once per app, with no stage up");
        }
        impl.ran_ = true;
        struct Down {
            AppImpl& impl;
            ~Down() { impl.downAll(); }
        } down{impl};
        return call(self, impl, std::forward<Fn>(fn));
    }

    // One mistake gives exactly one error: a run diagnostic, or the compiler's own inside a
    // generic callable. A member function's target is resolved before the stages come up.
    template <class Self, class Fn>
    static decltype(auto) call([[maybe_unused]] Self& self, AppImpl& impl, Fn&& fn) {
        using F = std::remove_cvref_t<Fn>;
        if constexpr (std::is_member_function_pointer_v<F>) {
            return callMember<typename MemberOf<F>::type, F>(self, impl, fn);
        } else if constexpr (std::is_invocable_v<Fn>) {
            impl.upAll();
            if constexpr (std::is_invocable_v<Fn, Self&>) {
                return std::forward<Fn>(fn)(self);
            } else {
                return std::forward<Fn>(fn)();
            }
        } else if constexpr (std::is_class_v<F> && !hasPlainCallOperator<F>) {
            // A generic lambda is called with the app directly, so an error in its body is reported
            // once by the compiler instead of turning into "not callable".
            impl.upAll();
            return std::forward<Fn>(fn)(self);
        } else if constexpr (std::is_invocable_v<Fn, Self&>) {
            impl.upAll();
            return std::forward<Fn>(fn)(self);
        } else {
            return RunNotCallable<Fn>{};
        }
    }
    // C is a component, or an interface. The diagnostics name template parameters, not local
    // aliases, which MSVC would print by their own names.
    template <class C, class F, class Self>
    static decltype(auto) callMember([[maybe_unused]] Self& self, AppImpl& impl, [[maybe_unused]] F fn) {
        constexpr Resolution resolution = resolutionOf<C>();
        if constexpr (resolution == Resolution::broken) {
            if constexpr (isPassed<typename Info::template RootBroken<C>>) {
                return RunMistake{};
            } else {
                return RunTargetMistake<typename Info::template RootBroken<C>>{};
            }
        } else if constexpr (resolution == Resolution::none) {
            return RunTargetNotComposed<C, F>{};
        } else if constexpr (resolution == Resolution::ambiguous) {
            return RunTargetAmbiguous<C, typename Info::template Providers<C>>{};
        } else if constexpr (resolution == Resolution::partial) {
            return RunTargetNotInEveryRun<C, typename Info::template ChoiceOf<C>>{};
        } else if constexpr (!std::is_invocable_v<F, C&>) {
            return RunTargetNotCallable<F>{};
        } else {
            C& target = impl.template get<C>();
            impl.upAll();
            return (target.*fn)();
        }
    }

private:
    friend struct StageAccess;

    template <class... Xs>
    static constexpr void checkExternals() {
        using Diagnosis = std::conditional_t<!wellFormed || std::is_same_v<TypeList<Xs...>, Externals>, Passed,
                                             ExternalsMismatch<Externals, TypeList<Xs...>>>;
        static_assert(sizeof(Diagnosis) > 0);
    }

    // One mistake, one error: an invalid composition is reported there, not by a lookup.
    template <class T>
    static constexpr Resolution resolutionOf() {
        if constexpr (wellFormed) {
            return Info::template resolution<T>;
        } else {
            return Resolution::single;
        }
    }

    // ---- Per position in construction order (k): what the component is.
    template <class... Sorted_>
    static constexpr std::array<std::size_t, sizeof...(Sorted_)> indicesOf(TypeList<Sorted_...>) noexcept {
        return {Info::template index<Sorted_>...};
    }
    static constexpr std::array<std::size_t, N> indexAt = indicesOf(Sorted{});
    template <class C>
    static constexpr std::size_t positionOf = [] {
        std::size_t k = 0;
        while (k < N && indexAt[k] != Info::template index<C>) ++k;
        return k;
    }();
    template <class... Sorted_>
    static constexpr std::array<std::string_view, sizeof...(Sorted_)> namesOf(TypeList<Sorted_...>) noexcept {
        return {typeName<Sorted_>()...};
    }
    static constexpr std::array<std::string_view, N> names = namesOf(Sorted{});
    template <class... Sorted_>
    static constexpr std::array<bool, sizeof...(Sorted_)> externalsOf(TypeList<Sorted_...>) noexcept {
        return {contains<Sorted_, Externals>...};
    }
    static constexpr std::array<bool, N> externalAt = externalsOf(Sorted{});
    template <class... Sorted_>
    static constexpr std::array<bool, sizeof...(Sorted_)> pinnedOf(TypeList<Sorted_...>) noexcept {
        return {(contains<Sorted_, typename Pol::Pinned> && !contains<Sorted_, Externals>)...};
    }
    static constexpr std::array<bool, N> pinnedAt = pinnedOf(Sorted{});
    // takesPart[s][k]: the component at k takes part in the app's stage s.
    template <class S, class... Sorted_>
    static constexpr std::array<bool, sizeof...(Sorted_)> takesPartOf(TypeList<Sorted_...>) noexcept {
        return {(contains<S, StagesOf<Sorted_>> && !contains<Sorted_, Externals>)...};
    }
    static constexpr std::array<std::array<bool, N>, stageCount> takesPart{takesPartOf<Ss>(Sorted{})...};

    // The dependency edges by position: what the scheduler waits for.
    static bool ordered(std::size_t k, std::size_t m) noexcept { return Info::graph[indexAt[k]][indexAt[m]]; }

    Where whereAt(std::size_t k) const noexcept {
        if (!async_) return Where::local;
        if (pinnedAt[k]) return Where::pinned;
        return Pol::pool ? Where::pool : Where::local;
    }
    template <class C>
    auto& slot() noexcept {
        return static_cast<typename SlotForImpl<Info, Externals, C>::type&>(storage_);
    }

    void record(step s, std::string_view stage, std::string_view name, std::chrono::steady_clock::time_point begin,
                bool failed) noexcept {
        const auto duration = std::chrono::steady_clock::now() - begin;
        const std::lock_guard lock(timingsMutex_);
        try {  // reserved for one pass; keel::testing cycles may grow it
            timings_.push_back(
                timing{name, s, stage, std::chrono::duration_cast<std::chrono::nanoseconds>(duration), failed});
        } catch (...) {  // std::bad_alloc: the entry is lost, the step isn't
        }
    }

    // ---- Construction.
    template <class... Xs>
    void constructAll(bool async, Xs&... externals) {
        async_ = async;
        timings_.reserve(N * (2 + 2 * stageCount));
        bindExternals(externals...);
        try {
            constructStage(staged);  // keel::boot<...>, or everything
            if constexpr (staged) {
                if constexpr (Checks::ok) pickEach(std::make_index_sequence<Info::choiceCount>{});
                constructStage(false);
            }
        } catch (...) {
            destroyAll();
            throw;
        }
    }
    template <class... Xs>
    void bindExternals([[maybe_unused]] Xs&... externals) {
        if constexpr (wellFormed && std::is_same_v<TypeList<Xs...>, Externals>) (slot<Xs>().bind(externals), ...);
    }

    template <class C>
    static void constructAt([[maybe_unused]] AppImpl& app) {
        if constexpr (!contains<C, Externals> && Checks::ok) app.template constructOne<C>();
    }
    template <class... Sorted_>
    static constexpr std::array<void (*)(AppImpl&), sizeof...(Sorted_)> constructorsOf(TypeList<Sorted_...>) noexcept {
        return {&constructAt<Sorted_>...};
    }
    static constexpr std::array<void (*)(AppImpl&), N> constructors = constructorsOf(Sorted{});

    template <class C>
    void constructOne() {
        constexpr std::string_view name = typeName<C>();
        auto& s = slot<C>();
        const auto begin = std::chrono::steady_clock::now();
        try {
            s.build([this, &s] { return make<C>(s.extra(), std::make_index_sequence<listSize<UsesOf<C>>>{}); });
        } catch (...) {
            record(step::construct, {}, name, begin, true);
            throw;  // unchanged
        }
        record(step::construct, {}, name, begin, false);
    }
    template <class C, class Arrays, std::size_t... Is>
    C make([[maybe_unused]] Arrays& arrays, std::index_sequence<Is...>) {
        using Uses = UsesOf<C>;
        if constexpr (constructionOf<C> == Construction::fromDependencies) {
            return C(typename UsesFrom<Uses>::type(handed<AtOrVoid<Uses, Is>>(std::get<Is>(arrays))...));
        } else if constexpr (constructionOf<C> == Construction::fromValues) {
            return C(handed<AtOrVoid<Uses, Is>>(std::get<Is>(arrays))...);
        } else {
            return C();
        }
    }
    // The value of one entry: its provider, nullptr, or the built providers in construction order.
    template <class E, class Array>
    Handed<E> handed([[maybe_unused]] Array& array) {
        using T = typename Split<E>::target;
        if constexpr (Split<E>::use == Use::required) {
            T* found = builtProvider<T>(std::make_index_sequence<Info::template providerCount<T>>{});
            if (found == nullptr) throw error(concat({"keel: ", typeName<T>(), " is not built"}));  // checked at compile time
            return *found;
        } else if constexpr (Split<E>::use == Use::optional) {
            return builtProvider<T>(std::make_index_sequence<Info::template providerCount<T>>{});
        } else {
            std::size_t n = 0;
            fillAll<T>(array, n, std::make_index_sequence<Info::template providerCount<T>>{});
            return std::span<T* const>(array.data(), n);
        }
    }
    template <class T, class Array, std::size_t... Js>
    void fillAll([[maybe_unused]] Array& array, [[maybe_unused]] std::size_t& n, std::index_sequence<Js...>) {
        for (auto provider : providerTable<T>(std::index_sequence<Js...>{})) {
            if (T* p = provider(*this)) array[n++] = p;
        }
    }
    // Per provider of T, in construction order: a function giving it as a T*, or nullptr if not built.
    template <class T, std::size_t J>
    static T* providerAt(AppImpl& app) noexcept {
        return app.template builtAs<T, typename Info::template At<Info::template providersInOrder<T>[J]>>();
    }
    template <class T, std::size_t... Js>
    static constexpr std::array<T* (*)(AppImpl&) noexcept, sizeof...(Js)> providerTable(std::index_sequence<Js...>) noexcept {
        return {&providerAt<T, Js>...};
    }

    // The components of one construction stage: keel::boot<...> (bootOnly), or the rest: what's
    // always there, and the members of the options picked. Externals are bound, not constructed.
    class ConstructSteps final : public Steps {
    public:
        ConstructSteps(AppImpl& app, bool bootOnly) : app_(app) {
            positions_.reserve(N);
            for (std::size_t k = 0; k < N; ++k) {
                if (!externalAt[k] && app.inStage(k, bootOnly)) positions_.push_back(k);
            }
        }
        std::size_t size() const noexcept override { return positions_.size(); }
        Where where(std::size_t i) const noexcept override { return app_.whereAt(positions_[i]); }
        Worker* worker(std::size_t i) const noexcept override { return app_.workers_[positions_[i]].get(); }
        bool waitsFor(std::size_t i, std::size_t j) const noexcept override {
            return ordered(positions_[i], positions_[j]);
        }
        void run(std::size_t i) override { constructors[positions_[i]](app_); }
        const std::vector<std::size_t>& positions() const noexcept { return positions_; }

    private:
        AppImpl& app_;
        std::vector<std::size_t> positions_;
    };
    void constructStage(bool bootOnly) {
        ConstructSteps steps(*this, bootOnly);
        for (std::size_t k : steps.positions()) {
            if (whereAt(k) != Where::pinned) continue;
            try {
                workers_[k] = std::make_unique<Worker>();
            } catch (...) {  // std::system_error: no thread; recorded like a constructor that threw
                record(step::construct, {}, names[k], std::chrono::steady_clock::now(), true);
                throw;
            }
        }
        runSteps(steps);
    }
    bool inStage(std::size_t k, bool bootOnly) const noexcept {
        const std::size_t i = indexAt[k];
        const bool in = bootOnly ? Info::boot[i] : !staged || !Info::boot[i];
        return in && present(i);
    }
    // After the choices: in the main list or keel::boot<...>, or in an option that was picked.
    bool present(std::size_t i) const noexcept {
        if (Info::always[i]) return true;
        for (std::size_t c = 0; c < Info::choiceCount; ++c) {
            if (((Info::masks[i][c] >> picks_[c]) & 1) != 0) return true;
        }
        return false;
    }

    // ---- Destruction: in reverse construction order, each on the thread it was constructed on.
    void destroyAll() noexcept {
        for (std::size_t k = N; k-- > 0;) destroyers[k](*this);
    }
    template <class C>
    static void destroyAt(AppImpl& app) noexcept {
        std::unique_ptr<Worker> worker = std::move(app.workers_[positionOf<C>]);
        if constexpr (!contains<C, Externals>) {
            auto& s = app.template slot<C>();
            if (s.built()) {
                auto destroy = [&app, &s] {
                    const auto begin = std::chrono::steady_clock::now();
                    s.destroy();
                    app.record(step::destroy, {}, typeName<C>(), begin, false);
                };
                if (worker) {
                    worker->call(destroy);
                } else {
                    destroy();
                }
            }
        }
    }  // the worker's thread ends here
    template <class... Sorted_>
    static constexpr std::array<void (*)(AppImpl&) noexcept, sizeof...(Sorted_)> destroyersOf(
        TypeList<Sorted_...>) noexcept {
        return {&destroyAt<Sorted_>...};
    }
    static constexpr std::array<void (*)(AppImpl&) noexcept, N> destroyers = destroyersOf(Sorted{});

    // ---- Stages.
    using UpFn = void (*)(AppImpl&);
    using DownFn = void (*)(AppImpl&) noexcept;
    template <class S, class C>
    static void upAt([[maybe_unused]] AppImpl& app) {
        if constexpr (canDo<C, S> && Checks::ok) {
            const auto begin = std::chrono::steady_clock::now();
            try {
                S::up(app.template slot<C>().get());
            } catch (...) {
                app.record(step::up, S::name, typeName<C>(), begin, true);
                throw;
            }
            app.record(step::up, S::name, typeName<C>(), begin, false);
        }
    }
    template <class S, class C>
    static void downAt([[maybe_unused]] AppImpl& app) noexcept {
        if constexpr (canDo<C, S> && Checks::ok) {
            const auto begin = std::chrono::steady_clock::now();
            S::down(app.template slot<C>().get());
            app.record(step::down, S::name, typeName<C>(), begin, false);
        }
    }
    template <class S, class C>
    static constexpr UpFn upFnOf() noexcept {
        if constexpr (contains<S, StagesOf<C>> && !contains<C, Externals>) {
            return &upAt<S, C>;
        } else {
            return nullptr;
        }
    }
    template <class S, class C>
    static constexpr DownFn downFnOf() noexcept {
        if constexpr (contains<S, StagesOf<C>> && !contains<C, Externals>) {
            return &downAt<S, C>;
        } else {
            return nullptr;
        }
    }
    template <class S, class... Sorted_>
    static constexpr std::array<UpFn, sizeof...(Sorted_)> upsOf(TypeList<Sorted_...>) noexcept {
        return {upFnOf<S, Sorted_>()...};
    }
    template <class S, class... Sorted_>
    static constexpr std::array<DownFn, sizeof...(Sorted_)> downsOf(TypeList<Sorted_...>) noexcept {
        return {downFnOf<S, Sorted_>()...};
    }
    static constexpr std::array<std::array<UpFn, N>, stageCount> ups{upsOf<Ss>(Sorted{})...};
    static constexpr std::array<std::array<DownFn, N>, stageCount> downs{downsOf<Ss>(Sorted{})...};

    // Every built component is a step, so that the order holds through those that don't take part.
    class StageSteps final : public Steps {
    public:
        StageSteps(AppImpl& app, std::size_t s) : app_(app), s_(s) {
            positions_.reserve(N);
            for (std::size_t k = 0; k < N; ++k) {
                if (!externalAt[k] && app.isBuilt(k)) positions_.push_back(k);
            }
        }
        std::size_t size() const noexcept override { return positions_.size(); }
        Where where(std::size_t i) const noexcept override {
            const std::size_t k = positions_[i];
            return takesPart[s_][k] ? app_.whereAt(k) : Where::local;
        }
        Worker* worker(std::size_t i) const noexcept override { return app_.workers_[positions_[i]].get(); }
        bool waitsFor(std::size_t i, std::size_t j) const noexcept override {
            return ordered(positions_[i], positions_[j]);
        }
        void run(std::size_t i) override {
            const std::size_t k = positions_[i];
            if (!takesPart[s_][k]) return;
            ups[s_][k](app_);
            app_.stageUp_[k] |= std::uint64_t{1} << s_;
        }

    private:
        AppImpl& app_;
        std::size_t s_;
        std::vector<std::size_t> positions_;
    };
    bool isBuilt(std::size_t k) noexcept { return builtAt[k](*this); }
    template <class C>
    static bool builtAtImpl(AppImpl& app) noexcept {
        return app.template slot<C>().built();
    }
    template <class... Sorted_>
    static constexpr std::array<bool (*)(AppImpl&) noexcept, sizeof...(Sorted_)> builtOf(TypeList<Sorted_...>) noexcept {
        return {&builtAtImpl<Sorted_>...};
    }
    static constexpr std::array<bool (*)(AppImpl&) noexcept, N> builtAt = builtOf(Sorted{});

    // Strong guarantee: if it throws, the components that finished stage s are brought down for it.
    void upStage(std::size_t s) {
        try {
            StageSteps steps(*this, s);
            runSteps(steps);
        } catch (...) {
            downStage(s);
            throw;
        }
        level_ = s + 1;
    }
    void downStage(std::size_t s) noexcept {
        for (std::size_t k = N; k-- > 0;) {
            if (((stageUp_[k] >> s) & 1) == 0) continue;
            stageUp_[k] &= ~(std::uint64_t{1} << s);
            if (Worker* w = workers_[k].get()) {
                auto down = [this, s, k] { downs[s][k](*this); };
                w->call(down);
            } else {
                downs[s][k](*this);
            }
        }
        level_ = s;
    }
    void upAll() {
        for (std::size_t s = level_; s < stageCount; ++s) upStage(s);
    }
    void downAll() noexcept {
        while (level_ > 0) downStage(level_ - 1);
    }

    // ---- Choices and lookups.
    template <std::size_t... Ks>
    void pickEach(std::index_sequence<Ks...>) {
        ((picks_[Ks] = pickOf<AtOrVoid<typename Info::Places::Choices, Ks>>(
              typename ChooseOf<AtOrVoid<typename Info::Places::Choices, Ks>>::Reads{})),
         ...);
    }
    template <class Ch, class... Ts>
    std::size_t pickOf(TypeList<Ts...>) {
        return Ch::choose(bootComponent<Ts>()...).index();
    }
    template <class T>
    T& bootComponent() {
        return *builtAs<T, typename Info::template At<Info::template providersInOrder<T>[0]>>();
    }

    template <class T, std::size_t... Js>
    T* builtProvider(std::index_sequence<Js...>) {
        for (auto provider : providerTable<T>(std::index_sequence<Js...>{})) {
            if (T* p = provider(*this)) return p;
        }
        return nullptr;
    }
    template <class T, class C>
    T* builtAs() noexcept {
        if constexpr (convertsTo<C, T>()) {
            auto& s = slot<C>();
            if (s.built()) return static_cast<T*>(&s.get());
        }
        return nullptr;
    }

    // ---- to_dot().
    template <class C>
    using EdgeEntries = std::conditional_t<contains<C, Externals>, TypeList<>, EntriesOf<C>>;

    // Calls visit.template operator()<T>() once per type a component depends on.
    template <class Visit>
    static void forEachReferred(Visit&& visit) {
        std::vector<TypeId> seen;
        referredBy(visit, seen, Sorted{});
    }
    template <class Visit>
    static void referredBy(Visit&, std::vector<TypeId>&, TypeList<>) {}
    template <class Visit, class First, class... Rest>
    static void referredBy(Visit& visit, std::vector<TypeId>& seen, TypeList<First, Rest...>) {
        referredIn(visit, seen, EdgeEntries<First>{});
        referredBy(visit, seen, TypeList<Rest...>{});
    }
    template <class Visit, class... Entries>
    static void referredIn(Visit& visit, std::vector<TypeId>& seen, TypeList<Entries...>) {
        (referredAt<typename Split<Entries>::target, validEntry<Entries>>(visit, seen), ...);
    }
    template <class T, bool referral, class Visit>
    static void referredAt([[maybe_unused]] Visit& visit, [[maybe_unused]] std::vector<TypeId>& seen) {
        if constexpr (referral) {
            for (TypeId id : seen) {
                if (id == typeId<T>()) return;
            }
            seen.push_back(typeId<T>());
            visit.template operator()<T>();
        }
    }

    // Node n<i> is the i-th component of the composition; written in construction order (Ks).
    template <std::size_t... Ks>
    void dotNodes(std::string& out, const std::vector<std::string>& interfaces, std::index_sequence<Ks...>) const {
        using Write = void (*)(const AppImpl&, std::string&, const std::vector<std::string>&);
        static constexpr Write writers[] = {&dotNodeAt<Ks>..., nullptr};
        for (std::size_t k = 0; k < sizeof...(Ks); ++k) writers[k](*this, out, interfaces);
    }
    template <std::size_t K>
    static void dotNodeAt(const AppImpl& app, std::string& out, const std::vector<std::string>& interfaces) {
        constexpr std::size_t i = Info::order.index[K];
        app.template dotNode<typename Info::template At<i>>(out, i, K, interfaces[i]);
    }
    template <class C>
    void dotNode(std::string& out, std::size_t i, std::size_t k, std::string_view interfaces) const {
        out += concat({"  n", std::to_string(i), " [label=\""});
        appendDotEscaped(out, typeName<C>());
        out += interfaces;
        if (Info::external[i]) {
            out += "\\nexternal";
        } else if (Info::boot[i]) {
            out += "\\nboot";
        }
        dotOptionOf(out, i, std::make_index_sequence<Info::choiceCount>{});
        if (pinnedAt[k]) out += "\\nown thread";
        const bool notPicked = !const_cast<AppImpl&>(*this).template slot<C>().built();
        out += notPicked ? "\\n(not picked)\", color=gray, fontcolor=gray];\n" : "\"];\n";
    }
    template <std::size_t... Ks>
    static void dotOptionOf([[maybe_unused]] std::string& out, [[maybe_unused]] std::size_t i, std::index_sequence<Ks...>) {
        ((Info::masks[i][Ks] != 0
              ? (void)(out += "\\noption of ", appendDotEscaped(out, typeName<AtOrVoid<typename Info::Places::Choices, Ks>>()))
              : (void)0),
         ...);
    }
    template <class T, std::size_t... Js>
    static void dotInterfaces([[maybe_unused]] std::vector<std::string>& interfaces, std::index_sequence<Js...>) {
        using Write = void (*)(std::vector<std::string>&);
        static constexpr Write writers[] = {&dotInterface<T, Info::template providersInOrder<T>[Js]>..., nullptr};
        for (std::size_t j = 0; j < sizeof...(Js); ++j) writers[j](interfaces);
    }
    template <class T, std::size_t i>
    static void dotInterface(std::vector<std::string>& interfaces) {
        using C = typename Info::template At<i>;
        if constexpr (!std::is_same_v<C, T> && convertsTo<C, T>()) {  // a component that is T shows nothing
            interfaces[i] += "\\nprovides ";
            appendDotEscaped(interfaces[i], typeName<T>());
        }
    }
    template <std::size_t... Ks>
    static void dotEdges(std::string& out, std::index_sequence<Ks...>) {
        using Write = void (*)(std::string&);
        static constexpr Write writers[] = {&dotEdgesAt<Ks>..., nullptr};
        for (std::size_t k = 0; k < sizeof...(Ks); ++k) writers[k](out);
    }
    template <std::size_t K>
    static void dotEdgesAt(std::string& out) {
        constexpr std::size_t i = Info::order.index[K];
        using C = typename Info::template At<i>;
        dotEdgesOf<C>(out, i, EdgeEntries<C>{});
    }
    template <class C, class... Entries>
    static void dotEdgesOf([[maybe_unused]] std::string& out, [[maybe_unused]] std::size_t from, TypeList<Entries...>) {
        (dotEdgesOfEntry<C, Entries>(out, from), ...);
    }
    template <class C, class Entry>
    static void dotEdgesOfEntry(std::string& out, std::size_t from) {
        using T = typename Split<Entry>::target;
        static constexpr typename Info::Row targets = Info::template edgesOf<C, Entry>();
        appendDotEdges(out, from, targets, Checks::List::ids, typeId<T>(), dotStyle(Split<Entry>::use), typeName<T>());
    }
    static constexpr std::string_view dotStyle(Use use) noexcept {
        switch (use) {
            case Use::optional:
                return "style=dashed";
            case Use::ordering:
            case Use::orderingAll:
                return "style=dotted, arrowhead=empty";
            case Use::all:
                return "style=bold";
            case Use::optionalAll:
                return "style=\"bold,dashed\"";
            case Use::required:
                return "";
        }
        return "";
    }

    std::mutex timingsMutex_;
    std::vector<timing> timings_;  // in the order the calls finished
    std::array<std::unique_ptr<Worker>, N> workers_{};  // keel::own_thread components only
    Store storage_;
    std::array<std::size_t, Info::choiceCount> picks_{};  // per choice, the option picked
    std::array<std::uint64_t, N> stageUp_{};  // per position: bit s set while stage s is up for it
    std::size_t level_ = 0;  // how many of the app's stages are up, in order
    bool async_ = true;
    bool ran_ = false;
};

// keel::testing's access to one stage at a time.
struct StageAccess {
    template <class S, class App>
    static void up(App& a) {
        auto& impl = static_cast<typename App::Impl&>(a);
        constexpr std::size_t s = App::template stageIndex<S>;
        if (impl.ran_) throw error("keel: testing::up after run(): an app's stages come up once");
        if (impl.level_ != s) {
            throw error(concat({"keel: testing::up<", typeName<S>(),
                                ">(): stages come up one at a time, in the app's order; it isn't the next one"}));
        }
        impl.upStage(s);
    }
    template <class S, class App>
    static void down(App& a) {
        auto& impl = static_cast<typename App::Impl&>(a);
        constexpr std::size_t s = App::template stageIndex<S>;
        if (impl.level_ != s + 1) {
            throw error(concat({"keel: testing::down<", typeName<S>(),
                                ">(): stages go down one at a time, in reverse order; it isn't the last one up"}));
        }
        impl.downStage(s);
    }
};

template <class T>
inline constexpr bool isApp = false;
template <class C, class L, class P>
inline constexpr bool isApp<app<C, L, P>> = true;

template <class AppType, class Fn, class... Xs>
auto runApp(Fn&& fn, Xs&... externals) {
    if constexpr (!isApp<AppType>) {
        return NotAnApp<AppType>{};
    } else {
        AppType a(externals...);
        return a.run(std::forward<Fn>(fn));
    }
}

}  // namespace detail

template <class... Entries>
struct composition {
private:
    using Checks = detail::Analysis<detail::ExpandBundles<Entries...>, void>;
    using Info = typename Checks::Info;
    using Sorted = typename Info::Sorted;

    template <class C, class... Es>
    static constexpr std::size_t edgeCountOf(detail::TypeList<Es...>) {
        return (std::size_t{0} + ... + Info::count(Info::template edgesOf<C, Es>()));
    }
    template <class C>
    static constexpr std::size_t edgeCount() {
        if constexpr (Info::Places::template external<C>) {
            return 0;
        } else {
            return edgeCountOf<C>(detail::EntriesOf<C>{});
        }
    }
    template <class... Cs>
    static constexpr std::size_t edgesTotal(detail::TypeList<Cs...>) {
        constexpr std::size_t counts[] = {edgeCount<Cs>()..., 0};
        std::size_t total = 0;
        for (std::size_t c : counts) total += c;
        return total;
    }
    template <std::size_t... Os>
    static constexpr std::string_view optionOf(std::size_t i, std::index_sequence<Os...>) {
        std::string_view out;
        ((out = out.empty() && Info::masks[i][Os] != 0
                    ? detail::typeName<detail::AtOrVoid<typename Info::Places::Choices, Os>>()
                    : out),
         ...);
        return out;
    }
    static constexpr std::array<std::size_t, Info::size> positionOfIndex = [] {
        std::array<std::size_t, Info::size> out{};
        for (std::size_t k = 0; k < Info::size; ++k) out[Info::order.index[k]] = k;
        return out;
    }();
    template <class C, class Entry, std::size_t M>
    static constexpr void addEdgesOf(std::array<edge, M>& edges, std::size_t& n) {
        const typename Info::Row row = Info::template edgesOf<C, Entry>();
        for (std::size_t j = 0; j < Info::size; ++j) {
            if (row[j]) {
                edges[n++] = edge{positionOfIndex[Info::template index<C>], positionOfIndex[j],
                                  detail::edgeKindOf(detail::Split<Entry>::use)};
            }
        }
    }
    template <class C, class... Es>
    static constexpr auto edgesOfNode(detail::TypeList<Es...>) {
        std::array<edge, edgeCount<C>()> out{};
        std::size_t n = 0;
        (addEdgesOf<C, Es>(out, n), ...);  // a component's own entries: a short list
        return out;
    }
    // Per component, a constant of its own: each gets its own constexpr step budget.
    template <class C>
    static constexpr auto nodeEdges = [] {
        if constexpr (Info::Places::template external<C>) {
            return std::array<edge, 0>{};
        } else {
            return edgesOfNode<C>(detail::EntriesOf<C>{});
        }
    }();
    template <std::size_t E, class C>
    static constexpr void addNode(graph<Info::size, E>& g, std::size_t& n) {
        constexpr std::size_t i = Info::template index<C>;
        g.nodes[positionOfIndex[i]] = node{detail::typeName<C>(), Info::boot[i] && !Info::external[i],
                                           Info::external[i], optionOf(i, std::make_index_sequence<Info::choiceCount>{})};
        for (const edge& e : nodeEdges<C>) g.edges[n++] = e;
    }
    template <std::size_t E, class... Cs>
    static constexpr graph<Info::size, E> build(detail::TypeList<Cs...>) {
        graph<Info::size, E> g{};
        std::size_t n = 0;
        using Add = void (*)(graph<Info::size, E>&, std::size_t&);
        constexpr Add adders[] = {&addNode<E, Cs>..., nullptr};
        for (std::size_t k = 0; k < sizeof...(Cs); ++k) adders[k](g, n);
        return g;
    }

public:
    /// The composition as data, computed at compile time: nodes in construction order, and edges.
    static constexpr auto result() {
        static_assert(sizeof(detail::Report<typename Checks::Outcomes>) > 0);
        return build<edgesTotal(Sorted{})>(Sorted{});
    }
};

/// A statically composed application. Lifecycle: the app's stages, in order; Policy: where steps run.
template <class Composition, class Lifecycle = stages<start_stop>, class Policy = sequential>
class app {
    static_assert(detail::alwaysFalse<Composition>,
                  "keel::app<Composition, Lifecycle, Policy>: Composition is a keel::composition<...>, Lifecycle "
                  "a keel::stages<...>");
};
template <class... Entries, class... Ss, class Policy>
class app<composition<Entries...>, stages<Ss...>, Policy>
    : public detail::AppImpl<detail::ExpandBundles<Entries...>, detail::TypeList<Ss...>, Policy> {
    using Impl = detail::AppImpl<detail::ExpandBundles<Entries...>, detail::TypeList<Ss...>, Policy>;
    friend struct detail::StageAccess;

    template <class S>
    static constexpr std::size_t stageIndex = [] {
        static_assert(detail::contains<S, detail::TypeList<Ss...>>, "keel: the stage isn't one of this app's stages");
        return detail::indexIn<S, Ss...>;
    }();

public:
    using Impl::Impl;

    /// Brings every stage up in order, runs fn, brings every stage down in reverse; returns what fn
    /// returns. fn is fn(), fn(app&), or &C::f on a component (or interface) C. Once per app.
    template <class Fn>
    decltype(auto) run(Fn&& fn) {
        return Impl::runWith(*this, std::forward<Fn>(fn));
    }
    // So that run(&C::f) picks the overload of f that takes no arguments.
    template <class R, class C>
    decltype(auto) run(R (C::*fn)()) {
        return Impl::runWith(*this, fn);
    }
    template <class R, class C>
    decltype(auto) run(R (C::*fn)() const) {
        return Impl::runWith(*this, fn);
    }
};

/// Whether keel::app<Composition, Lifecycle> would pass the compile-time checks; never a compile error.
template <class Composition, class Lifecycle = stages<start_stop>>
inline constexpr bool is_valid = false;
template <class... Entries, class... Ss>
inline constexpr bool is_valid<composition<Entries...>, stages<Ss...>> =
    detail::Analysis<detail::ExpandBundles<Entries...>, detail::TypeList<Ss...>>::ok;

/// true, or the compile error keel::app<Composition, Lifecycle> would give.
template <class Composition, class Lifecycle = stages<start_stop>>
inline constexpr bool require_valid = sizeof(app<Composition, Lifecycle>) > 0;

/// Constructs AppType from the externals, runs fn and destroys it; returns fn's result by value.
template <class AppType, class Fn, class... Xs>
auto run(Fn&& fn, Xs&... externals) {
    return detail::runApp<AppType>(std::forward<Fn>(fn), externals...);
}
// So that run(&C::f) picks the overload of f that takes no arguments.
template <class AppType, class R, class C, class... Xs>
auto run(R (C::*fn)(), Xs&... externals) {
    return detail::runApp<AppType>(fn, externals...);
}
template <class AppType, class R, class C, class... Xs>
auto run(R (C::*fn)() const, Xs&... externals) {
    return detail::runApp<AppType>(fn, externals...);
}

/// One stage at a time, for tests. Stack order is a precondition (keel::error otherwise): up<S>
/// needs S to be the app's next stage, down<S> the last one up. If up<S> throws, the components
/// that finished S are brought down for it first.
namespace testing {
template <class S, class App>
void up(App& a) {
    detail::StageAccess::up<S>(a);
}
template <class S, class App>
void down(App& a) {
    detail::StageAccess::down<S>(a);
}
}  // namespace testing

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
