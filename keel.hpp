// keel.hpp: application-level components with declared dependencies.
//
// Single header, C++20, no RTTI.
// Generated from include/keel/ by tools/amalgamate.py; do not edit.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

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

/// A lifecycle step of a component, as recorded in keel::Timing: init is its constructor,
/// deinit its destructor.
enum class Phase { init, start, stop, deinit };

/// The name of a phase: "init", "start", "stop" or "deinit".
constexpr std::string_view toString(Phase phase) noexcept {
    switch (phase) {
        case Phase::init:
            return "init";
        case Phase::start:
            return "start";
        case Phase::stop:
            return "stop";
        case Phase::deinit:
            return "deinit";
    }
    return "?";
}

/// How long one lifecycle call of one component took; an entry of App::timings().
struct Timing {
    std::string_view component;            // the component's name, as in App::initOrder()
    Phase phase = Phase::init;
    std::chrono::nanoseconds duration{};   // measured with std::chrono::steady_clock
    bool failed = false;                   // start() threw; the rollback follows
};

namespace detail {
// Defined in type_name.hpp, which the single header places after this part.
template <class T>
constexpr std::string_view typeName();
}  // namespace detail

/// The name keel uses for T, as the compiler spells it.
template <class T>
constexpr std::string_view typeName() noexcept {
    return detail::typeName<T>();
}

namespace detail {

template <class... Ts>
struct TypeList {};

template <class T, class List>
struct ContainsImpl;
template <class T, class... Ts>
struct ContainsImpl<T, TypeList<Ts...>> : std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};
template <class T, class List>
inline constexpr bool contains = ContainsImpl<T, List>::value;

template <class... Ts>
struct UniqueImpl : std::true_type {};
template <class T, class... Ts>
struct UniqueImpl<T, Ts...> : std::bool_constant<!(std::is_same_v<T, Ts> || ...) && UniqueImpl<Ts...>::value> {};
template <class List>
struct UniqueList;
template <class... Ts>
struct UniqueList<TypeList<Ts...>> : UniqueImpl<Ts...> {};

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

// How an entry uses the type it names.
enum class Use { required, optional, ordering, all, optionalAll, orderingAll };

// What an entry of a keel::Component<...> list names (`target`), and how (`use`).
template <class D, Use U = Use::required>
struct Split {
    using target = D;
    static constexpr Use use = U;
};
template <class T>
struct Split<Optional<T>> : Split<T, Use::optional> {};
template <class T>
struct Split<After<T>> : Split<T, Use::ordering> {};
template <class I>
struct Split<All<I>> : Split<I, Use::all> {};
template <class I>
struct Split<Optional<All<I>>> : Split<I, Use::optionalAll> {};
template <class I>
struct Split<After<All<I>>> : Split<I, Use::orderingAll> {};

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

// Optional, After, All, and the markers that are base classes.
template <class T>
inline constexpr bool isMarker = Split<T>::use != Use::required;
template <class I>
inline constexpr bool isMarker<Provides<I>> = true;
template <>
inline constexpr bool isMarker<AsyncInit> = true;
template <>
inline constexpr bool isMarker<AsyncStart> = true;

// A type an entry may name: a class, not cv-qualified, not a marker. Anything else would never match.
template <class T>
inline constexpr bool couldBeComponent =
    std::is_class_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T> && !isMarker<T>;

template <class C>
inline constexpr bool isBundle = false;
template <class... Cs>
inline constexpr bool isBundle<Bundle<Cs...>> = true;

// An entry that names a type a component can be or provide; any other is InvalidDependency.
template <class Entry>
inline constexpr bool validEntry =
    couldBeComponent<typename Split<Entry>::target> && !isBundle<typename Split<Entry>::target>;
template <class... Entries>
using ValidTargets =
    Concat<std::conditional_t<validEntry<Entries>, TypeList<typename Split<Entries>::target>, TypeList<>>...>;

// The class an entry is about, under its qualifiers and markers: keel::Optional<const T&> is T.
template <class T>
struct StrippedImpl {
    using type = T;
};
template <class T>
struct StrippedImpl<Optional<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<After<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<All<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
struct StrippedImpl<Provides<T>> : StrippedImpl<std::remove_cvref_t<T>> {};
template <class T>
using Stripped = typename StrippedImpl<std::remove_cvref_t<T>>::type;

// T is what an invalid or duplicated entry is about: its accessors leave that one error alone.
template <class T, class... Entries>
inline constexpr bool listMistakeOn =
    ((!validEntry<Entries> && std::is_same_v<Stripped<typename Split<Entries>::target>, Stripped<T>>) || ...) ||
    (0 + ... + (validEntry<Entries> && std::is_same_v<typename Split<Entries>::target, T> ? 1 : 0)) > 1;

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
template <bool bundle, class Seen, class Repeated, class Out, class First, class... Rest>
struct ExpandFirst : Expand<Seen, Repeated, Append<Out, First>, Rest...> {};
template <class Seen, class Repeated, class Out, class First, class... Rest>
struct Expand<Seen, Repeated, Out, First, Rest...>
    : ExpandFirst<isBundle<First>, Seen, Repeated, Out, First, Rest...> {};
template <class Seen, class Repeated, class Out, class... Inner, class... Rest>
struct ExpandFirst<true, Seen, Repeated, Out, Bundle<Inner...>, Rest...>
    : std::conditional_t<
          contains<Bundle<Inner...>, Seen>,
          Expand<Seen,
                 std::conditional_t<contains<Bundle<Inner...>, Repeated>, Repeated, Append<Repeated, Bundle<Inner...>>>,
                 Out, Rest...>,
          Expand<Append<Seen, Bundle<Inner...>>, Repeated, Out, Inner..., Rest...>> {};

template <bool anyBundle, class... Cs>
struct ExpandImpl {
    using type = Expanded<TypeList<Cs...>>;
};
template <class... Cs>
struct ExpandImpl<true, Cs...> {
    using type = typename Expand<TypeList<>, TypeList<>, TypeList<>, Cs...>::Expanded;  // the base class
};
template <class... Cs>
using ExpandBundles = typename ExpandImpl<(isBundle<Cs> || ...), Cs...>::type;

}  // namespace detail

// Defined here, after couldBeComponent. I is checked in the constructor, not the class body:
// a failed check there would make every later use of the component an error.
template <class I>
struct Provides {
    constexpr Provides() noexcept {
        static_assert(detail::couldBeComponent<I>,
                      "keel: keel::Provides<I> needs an interface I that a dependency could name: a class type, "
                      "not const or volatile, not a reference, and not a keel marker (keel::Optional, keel::All, "
                      "...). Write keel::Provides<Storage>, not keel::Provides<const Storage>.");
    }
};

namespace detail {
// Lets keel know a type is a keel::Choice without knowing its options.
struct ChoiceMarker {};

template <class T, class... Ts>
inline constexpr std::size_t indexIn = [] {
    constexpr bool same[] = {std::is_same_v<T, Ts>...};
    std::size_t i = 0;
    while (i < sizeof...(Ts) && !same[i]) ++i;
    return i;
}();
}  // namespace detail

template <class... Options>
struct Choice : detail::ChoiceMarker {
    /// Which option choose() picked; made by pick<Option>().
    class Pick {
    public:
        constexpr std::size_t index() const noexcept { return index_; }

    private:
        friend struct Choice;
        constexpr explicit Pick(std::size_t index) noexcept : index_(index) {}
        std::size_t index_;
    };

    template <class Option>
    static constexpr Pick pick() noexcept {
        static_assert((std::is_same_v<Option, Options> || ...),
                      "keel: pick<Option>() needs one of this keel::Choice's options, as listed");
        return Pick(detail::indexIn<Option, Options...>);
    }
};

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

// Forward-declared for ComponentBase's friend declaration.
template <class... Dependencies>
class Component;

namespace detail {

class Registry;
class ComponentBase;

// What a lookup finds: a provider by its position in the App's init order, and how to reach
// the bound type from it. Defined before keel::Component<...>, whose getAll<I>() reads it.
struct Binding {
    std::size_t position;
    void* (*object)(ComponentBase&);  // the component, or its interface subobject
};

// Defined in diagnostics.hpp; keel::Component<...>'s constructor instantiates it.
template <class Base>
struct ComponentListCheck;

// Set by the App on the thread that constructs a component; ComponentBase() takes it.
struct Joining {
    Registry* registry;
    std::string_view name;
    bool asyncStart;
};
inline thread_local const Joining* joining = nullptr;

class ComponentBase {
public:
    ComponentBase() noexcept {
        if (joining == nullptr) return;  // not constructed by an App
        registry_ = joining->registry;
        name_ = joining->name;
        asyncStart_ = joining->asyncStart;
        joining = nullptr;  // for this component only, not for components it constructs
    }
    ComponentBase(const ComponentBase&) = delete;
    ComponentBase& operator=(const ComponentBase&) = delete;
    virtual ~ComponentBase() = default;

    /// The component's type name; empty if it wasn't constructed by an App.
    std::string_view componentName() const noexcept { return name_; }

protected:
    /// Begin activity; runs after every component is constructed. May throw.
    virtual void start() {}
    /// End activity; runs in reverse order, before any component is destroyed.
    virtual void stop() noexcept {}

private:
    friend class Registry;
    template <class...>
    friend class keel::Component;

    // A stopped component is ready again.
    enum class State : unsigned char { constructing, ready, started };

    void* lookup(TypeId id, std::string_view dependency, bool required) const;
    // Every component bound to id, in init order; pass each one to use(), which skips those not built.
    const std::vector<Binding>& lookupAll(TypeId id, std::string_view dependency) const;
    void checkCanUse(std::string_view accessor, std::string_view dependency) const;
    // nullptr if the provider isn't built (an option not picked).
    void* use(const Binding& binding, std::string_view dependency) const;

    Registry* registry_ = nullptr;
    std::string_view name_;
    bool asyncStart_ = false;

    // Written only by the thread running this component's step; ordered by Registry::Schedule.
    // Atomic so a lookup from a thread the component started itself isn't a data race.
    std::atomic<State> state_ = State::constructing;
};

}  // namespace detail

/// Base class of every component; lists its dependencies (see docs/dependencies.md).
template <class... Dependencies>
class Component : public detail::ComponentBase {
public:
    using Entries = detail::TypeList<Dependencies...>;  // as written
    using RequiredDependencies = detail::TargetsOf<Entries, detail::Use::required>;
    using OptionalDependencies = detail::TargetsOf<Entries, detail::Use::optional>;
    using AfterDependencies = detail::TargetsOf<Entries, detail::Use::ordering>;
    using AllDependencies = detail::TargetsOf<Entries, detail::Use::all, detail::Use::optionalAll>;
    using AfterAllDependencies = detail::TargetsOf<Entries, detail::Use::orderingAll>;
    // Only valid entries: an invalid one is InvalidDependency, even if listed twice.
    using DeclaredDependencies = detail::ValidTargets<Dependencies...>;

    // T, Optional<T>, After<T>, All<T>, Optional<All<T>> and After<All<T>> all name T: two are a duplicate.
    static constexpr bool uniqueEntries = detail::UniqueList<DeclaredDependencies>::value;

private:
    // Accessor asserts are skipped for a T the list itself is wrong about: one mistake, one error.
    template <class T>
    static constexpr bool checkedAccess = !detail::listMistakeOn<T, Dependencies...>;
    template <class T>
    static constexpr bool baseMarker = detail::isMarker<T> && detail::Split<T>::use == detail::Use::required;

public:
    // Checked here, not in the class body: a failed check there would make every later use an error.
    Component() noexcept { static_assert(sizeof(detail::ComponentListCheck<Component>) > 0); }

protected:
    /// A required dependency, usable from the constructor on (member initializers included).
    template <class T>
    T& getComponent() const {
        if constexpr (baseMarker<T> && checkedAccess<T>) {
            static_assert(!baseMarker<T>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<T>) {
            static_assert(!detail::contains<T, OptionalDependencies>,
                          "keel: T is declared keel::Optional<T>; use findComponent<T>(), which may return nullptr");
            static_assert(!detail::contains<T, AfterDependencies>,
                          "keel: T is declared keel::After<T>, which is ordering only; replace it with T to use T");
            static_assert(!detail::contains<T, AllDependencies>,
                          "keel: T is declared keel::All<T> or keel::Optional<keel::All<T>>; use getAll<T>()");
            static_assert(!detail::contains<T, AfterAllDependencies>,
                          "keel: T is declared keel::After<keel::All<T>>, which is ordering only; replace it with "
                          "keel::All<T> (or keel::Optional<keel::All<T>>) and use getAll<T>()");
            static_assert(detail::contains<T, DeclaredDependencies>,
                          "keel: getComponent<T>() requires T to be listed in this component's keel::Component<...>");
        }
        return *static_cast<T*>(lookup(detail::typeId<T>(), detail::typeName<T>(), true));
    }

    /// An optional dependency, or nullptr if not composed (or in an option not picked).
    template <class T>
    T* findComponent() const {
        if constexpr (baseMarker<T> && checkedAccess<T>) {
            static_assert(!baseMarker<T>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<T>) {
            static_assert(!detail::contains<T, RequiredDependencies>,
                          "keel: T is a required dependency; use getComponent<T>(), which never returns nullptr");
            static_assert(!detail::contains<T, AfterDependencies>,
                          "keel: T is declared keel::After<T>, which is ordering only; replace it with "
                          "keel::Optional<T> to use T");
            static_assert(!detail::contains<T, AllDependencies>,
                          "keel: T is declared keel::All<T> or keel::Optional<keel::All<T>>; use getAll<T>()");
            static_assert(!detail::contains<T, AfterAllDependencies>,
                          "keel: T is declared keel::After<keel::All<T>>, which is ordering only; replace it with "
                          "keel::All<T> (or keel::Optional<keel::All<T>>) and use getAll<T>()");
            static_assert(detail::contains<T, DeclaredDependencies>,
                          "keel: findComponent<T>() requires keel::Optional<T> in this component's "
                          "keel::Component<...>");
        }
        return static_cast<T*>(lookup(detail::typeId<T>(), detail::typeName<T>(), false));
    }

    /// Every provider of I, in init order (of the options, only those picked).
    template <class I>
    std::vector<I*> getAll() const {
        if constexpr (baseMarker<I> && checkedAccess<I>) {
            static_assert(!baseMarker<I>,
                          "keel: keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are "
                          "base classes, not dependencies: there is no component to look up");
        } else if constexpr (checkedAccess<I>) {
            static_assert(!detail::contains<I, RequiredDependencies>,
                          "keel: I is a required dependency (one provider); use getComponent<I>(), or replace it "
                          "with keel::All<I> to use every provider");
            static_assert(!detail::contains<I, OptionalDependencies>,
                          "keel: I is declared keel::Optional<I> (at most one provider); use findComponent<I>(), or "
                          "replace it with keel::Optional<keel::All<I>> to use every provider");
            static_assert(!detail::contains<I, AfterDependencies>,
                          "keel: I is declared keel::After<I>, which is ordering only; replace it with "
                          "keel::All<I> (or keel::Optional<keel::All<I>>) to use I");
            static_assert(!detail::contains<I, AfterAllDependencies>,
                          "keel: I is declared keel::After<keel::All<I>>, which is ordering only; replace it with "
                          "keel::All<I> (or keel::Optional<keel::All<I>>) to use I");
            static_assert(detail::contains<I, DeclaredDependencies>,
                          "keel: getAll<I>() requires keel::All<I> or keel::Optional<keel::All<I>> in this "
                          "component's keel::Component<...>");
        }
        constexpr std::string_view name = detail::typeName<I>();
        const std::vector<detail::Binding>& bindings = lookupAll(detail::typeId<I>(), name);
        std::vector<I*> out;
        out.reserve(bindings.size());  // the one allocation, if any provider may exist
        for (const detail::Binding& b : bindings) {
            if (void* object = use(b, name)) out.push_back(static_cast<I*>(object));
        }
        return out;
    }
};

namespace detail {

// Provides<I> listed by mistake (InvalidDependency) still counts as providing I, so that the
// mistake is the one error.
template <class Entry>
struct Listed {
    using provides = TypeList<>;
};
template <class I>
struct Listed<Provides<I>> {
    using provides = TypeList<I>;
};
template <class Entries>
struct ListedIn;
template <class... Entries>
struct ListedIn<TypeList<Entries...>> {
    using provides = Concat<TypeList<>, typename Listed<Entries>::provides...>;
};

// Deduced, so that members of C named like Component's own (Entries, ...) don't hide them.
template <class... Dependencies>
Component<Dependencies...>* componentBaseOf(Component<Dependencies...>*);
// A class template, so that each C is deduced once (an alias would deduce on every use).
template <class C>
struct ComponentInfo {
    using Base = std::remove_pointer_t<decltype(componentBaseOf(static_cast<C*>(nullptr)))>;
    using Entries = typename Base::Entries;
    using Listed = ListedIn<Entries>;
};
template <class C>
using ComponentOf = typename ComponentInfo<C>::Base;
template <class C>
using EntriesOf = typename ComponentInfo<C>::Entries;
template <class C>
using ListedOf = typename ComponentInfo<C>::Listed::provides;
template <class C>
inline constexpr bool uniqueEntriesOf = ComponentOf<C>::uniqueEntries;

// An entry init() checks: a required or Optional<T> dependency.
struct Need {
    TypeId id;
    std::string_view (*name)();
    Use use;
};
template <class Entry>
inline constexpr bool checkedAtInit = validEntry<Entry> && usedAs<Entry, Use::required, Use::optional>;

template <class... Entries>
inline constexpr std::array<Need, sizeof...(Entries)> needsOf{
    {Need{typeId<typename Split<Entries>::target>(), &typeName<typename Split<Entries>::target>,
          Split<Entries>::use}...}};
template <>
inline constexpr std::array<Need, 0> needsOf<>{};

template <class List>
struct NeedsImpl;
template <class... Entries>
struct NeedsImpl<TypeList<Entries...>> {
    using Checked = Concat<std::conditional_t<checkedAtInit<Entries>, TypeList<Entries>, TypeList<>>...>;
};
template <class List>
struct NeedsTable;
template <class... Entries>
struct NeedsTable<TypeList<Entries...>> {
    static constexpr const std::array<Need, sizeof...(Entries)>& table = needsOf<Entries...>;
};
template <class C>
using Needs = NeedsTable<typename NeedsImpl<EntriesOf<C>>::Checked>;

// Public and once (else InaccessibleBase at compose time).
template <class C>
inline constexpr bool hasAsyncInit = std::is_convertible_v<C*, AsyncInit*>;
template <class C>
inline constexpr bool hasAsyncStart = std::is_convertible_v<C*, AsyncStart*>;

// A base class of C, but not a public one, or more than once. Only for a complete C.
template <class Base, class C>
inline constexpr bool hiddenBase = std::is_base_of_v<Base, C> && !std::is_convertible_v<C*, Base*>;

// The pointer conversion checks access and ambiguity, and is false for an incomplete I.
template <class C, class I>
constexpr bool implements() {
    if constexpr (couldBeComponent<I>) {
        return std::is_convertible_v<C*, I*>;
    } else {
        return false;
    }
}

// The pointer conversion checks access and ambiguity. An incomplete T is not a component.
template <class T>
constexpr bool derivesFromComponentImpl() {
    if constexpr (std::is_class_v<T>) {
        return std::is_convertible_v<T*, ComponentBase*> && requires { componentBaseOf(static_cast<T*>(nullptr)); };
    } else {
        return false;
    }
}
template <class T>
inline constexpr bool derivesFromComponent = derivesFromComponentImpl<T>();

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

// The component's constructor and compose<...> share this instantiation: a duplicate is one error.
template <class Base>
struct ComponentListCheck {
    static_assert(Base::uniqueEntries,
                  "keel: a dependency is listed twice in keel::Component<...> (T, keel::Optional<T>, "
                  "keel::After<T>, keel::All<T>, keel::Optional<keel::All<T>> and keel::After<keel::All<T>> count "
                  "as the same)");
};

template <class Component, class Dependency>
struct MissingDependency {
    static_assert(fixed<MissingDependency>,
                  "keel: missing dependency: the Component in MissingDependency<Component, Dependency> needs "
                  "Dependency, and no composed component is or provides it.");
};

template <class Component, class Interface, class Providers>
struct AmbiguousDependency {
    static_assert(fixed<AmbiguousDependency>,
                  "keel: ambiguous dependency: the Component in AmbiguousDependency<Component, Interface, "
                  "TypeList<Providers...>> needs one Interface (as Interface, keel::Optional<Interface> or "
                  "keel::After<Interface>), and each of the Providers is or provides it. Compose only one of "
                  "them, depend on the one you want by its own type, depend on keel::All<Interface> to use all of "
                  "them (keel::After<keel::All<Interface>> to come after all of them), or let configuration "
                  "choose: make them options of one keel::Choice<...>, so that exactly one is built.");
};

template <class Component, class Interface>
struct MissingProvider {
    static_assert(fixed<MissingProvider>,
                  "keel: the Component in MissingProvider<Component, Interface> lists keel::All<Interface>, which "
                  "needs at least one provider, and no composed component is or provides Interface. Compose one, "
                  "or depend on keel::Optional<keel::All<Interface>> if none is fine.");
};

template <class Component, class T, class Choice>
struct NotInEveryRun {
    static_assert(fixed<NotInEveryRun>,
                  "keel: the Component in NotInEveryRun<Component, T, Choice> requires T (for keel::All<T>, at "
                  "least one provider), and T, or every provider of it, is in options of Choice that may not be "
                  "picked when Component is there. Depend on keel::Optional<T> (keel::Optional<keel::All<T>>) and "
                  "handle nullptr (none), put T or a provider of it in every option of Choice, or list it in the "
                  "main list. A component inside an option may require what the same option brings.");
};

template <class Component, class T>
struct BootDependsOnMain {
    static_assert(fixed<BootDependsOnMain>,
                  "keel: the Component in BootDependsOnMain<Component, T> is in keel::Boot<...>, which comes up "
                  "before anything else, and depends on T, which is (or is provided by) a component outside "
                  "keel::Boot<...>. Move T into keel::Boot<...> too, if a choice needs it, or move Component out.");
};

template <class Component>
struct BootNotNeeded {
    static_assert(fixed<BootNotNeeded>,
                  "keel: the Component in BootNotNeeded<Component> is in keel::Boot<...>, but no keel::Choice's "
                  "choose() reads it, directly or through its dependencies. keel::Boot<...> holds what the choices "
                  "need, and only that: move Component to the main list.");
};

template <class... None>
struct BootListedTwice {
    static_assert(fixed<BootListedTwice>,
                  "keel: keel::Boot<...> is listed more than once; list every boot component in one keel::Boot<...>");
};

template <class Choice>
struct BadChoose {
    static_assert(fixed<BadChoose>,
                  "keel: the Choice in BadChoose<Choice> needs one function `static Pick choose(const T&...)`: "
                  "static, not a template, not overloaded, returning Pick (made by pick<Option>()), each parameter "
                  "a reference to a component of keel::Boot<...> (or an interface one of them provides).");
};

template <class Choice, class T>
struct ChooseReadsOutsideBoot {
    static_assert(fixed<ChooseReadsOutsideBoot>,
                  "keel: the choose() of the Choice in ChooseReadsOutsideBoot<Choice, T> takes T, and T is not one "
                  "component of keel::Boot<...> (nor provided by exactly one). Choices are made once keel::Boot<...> "
                  "is up, before anything else is built: list T (or its provider) in keel::Boot<...>.");
};

template <class Choice, class Option>
struct InvalidOption {
    static_assert(fixed<InvalidOption>,
                  "keel: the Option in InvalidOption<Choice, Option> can't be an option of Choice: an option is a "
                  "component, a keel::Bundle<...> of components, or keel::None, and each is listed once. A "
                  "keel::Choice or keel::Boot<...> can't be an option.");
};

template <class Choice, class Component>
struct ListedAndOption {
    static_assert(fixed<ListedAndOption>,
                  "keel: the Component in ListedAndOption<Choice, Component> is in an option of Choice and also in "
                  "the main list or keel::Boot<...>, where it is always built. Keep one: in the option if it should "
                  "exist only when the option is picked.");
};

template <class Component, class T, class Derived>
struct UndeclaredProvider {
    static_assert(fixed<UndeclaredProvider>,
                  "keel: the Component in UndeclaredProvider<Component, T, Derived> depends on T (as T, "
                  "keel::Optional<T>, keel::After<T>, keel::All<T>, ...), and Derived derives from T without "
                  "providing it: keel matches exact types, so Derived isn't used as a T. Derive Derived from "
                  "keel::Provides<T> too (publicly); if T is itself a component, compose T, or derive T from "
                  "keel::Provides<T> so that its subclasses provide it; or depend on Derived.");
};

template <class Component, class Interface>
struct NotDerivedFromInterface {
    static_assert(fixed<NotDerivedFromInterface>,
                  "keel: the Component in NotDerivedFromInterface<Component, Interface> derives from "
                  "keel::Provides<Interface> but doesn't derive from "
                  "Interface publicly and unambiguously (or Interface isn't defined at this point)");
};

template <class Component, class Base>
struct InaccessibleBase {
    static_assert(fixed<InaccessibleBase>,
                  "keel: the Component in InaccessibleBase<Component, Base> derives from Base privately (the "
                  "default for class), protectedly or more than once, so keel can't see it. Derive from Base "
                  "publicly, once: class C : public keel::Component<...>, public Base; if a base class of "
                  "Component already derives from Base, don't derive from it again.");
};

// One error per mistaken provider of one interface.
template <class... Failures>
struct ProviderFailures : Failures... {};

template <class Component, class Entry>
struct InvalidDependency {
    static_assert(fixed<InvalidDependency>,
                  "keel: the Component in InvalidDependency<Component, Entry> lists Entry in its "
                  "keel::Component<...>, which lists only dependencies, and Entry isn't one. It is a keel marker "
                  "that is a base class (keel::Provides<I>, keel::AsyncInit, keel::AsyncStart: inherit it next "
                  "to keel::Component<...>), a keel::Bundle<...> (list its "
                  "components), keel::All<keel::Optional<I>> (write keel::Optional<keel::All<I>>), or names a "
                  "type no dependency can name (T in T, keel::Optional<T>, keel::After<T> and keel::All<T> must be "
                  "a class type, not a reference, not const/volatile, and not itself a keel marker)");
};

template <class Bundle>
struct DuplicateBundle {
    static_assert(fixed<DuplicateBundle>,
                  "keel: the Bundle in DuplicateBundle<Bundle> is reached more than once in compose<...> (listed "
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
                  "keel: the T in NotAComponent<T> is in compose<...> but doesn't derive publicly, and once, "
                  "from keel::Component<...> (or isn't defined at this point). A keel::Bundle<...> is expanded "
                  "only when listed as is: not const, and not through a class derived from it");
};

template <class T>
struct DuplicateComponent {
    static_assert(fixed<DuplicateComponent>,
                  "keel: the T in DuplicateComponent<T> is listed more than once in compose<...> (counting the "
                  "components of each keel::Bundle<...>: two bundles may both contain T)");
};

template <class T>
struct AbstractComponent {
    static_assert(fixed<AbstractComponent>,
                  "keel: the T in AbstractComponent<T> is abstract: compose concrete components.");
};

// A template only so that the assertion is dependent.
template <class... None>
struct EmptyComposition {
    static_assert(fixed<EmptyComposition>, "keel: compose<...> needs at least one component");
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
                  "keel: getComponent<T>(): the T in NotInApp<T> is neither a component of this App nor provided "
                  "by one. Keel matches exact types: a component that derives from T must also derive from "
                  "keel::Provides<T> (for a subclass of a component T, T itself must)");
};
template <class Interface, class Providers>
struct AmbiguousInterface {
    static_assert(fixed<AmbiguousInterface>,
                  "keel: getComponent<I>(): each of the Providers in AmbiguousInterface<I, TypeList<Providers...>> "
                  "provides I: get a specific one by its own type (if I itself is one of them, compose only one), "
                  "or make them options of one keel::Choice<...>");
};

template <class C, class MemberFunction>
struct RunTargetNotComposed : RunMistake {
    static_assert(fixed<RunTargetNotComposed>,
                  "keel: run(&C::f) calls f on the component C (or on the one component that provides C), and "
                  "the C in RunTargetNotComposed<C, F> is neither in this App's compose<...> list nor provided by "
                  "one of its components. Keel matches exact types, and a member function inherited from a base "
                  "class names the base: derive the component from keel::Provides<Base> too, or call it from a "
                  "lambda");
};
template <class Interface, class Providers>
struct RunTargetAmbiguous : RunMistake {
    static_assert(fixed<RunTargetAmbiguous>,
                  "keel: run(&I::f) calls f on the one component that provides I, and each of the Providers in "
                  "RunTargetAmbiguous<I, TypeList<Providers...>> provides it: call it from a lambda on the one "
                  "you want, or make them options of one keel::Choice<...>");
};
// As a base, the composition mistake run(&C::f) runs into is reported once with the others.
template <class Mistake>
struct RunTargetMistake : RunMistake, Mistake {};
template <class C, class Choice>
struct RunTargetNotInEveryRun : RunMistake {
    static_assert(fixed<RunTargetNotInEveryRun>,
                  "keel: run(&C::f) calls f on the one component that is or provides C, and the C in "
                  "RunTargetNotInEveryRun<C, Choice> is only in options of Choice that may not be picked. Call it "
                  "from a lambda that looks it up first (app.getComponent<C>() throws keel::Error when it isn't "
                  "built), or run a member function of a component that is always there.");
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
                  "keel: run(fn) needs fn callable with no arguments or with the App (App&), or a member function "
                  "of a component (&C::f); the Fn in RunNotCallable<Fn> is neither");
};
template <class T>
struct NotAnApp : RunMistake {
    static_assert(fixed<NotAnApp>,
                  "keel: keel::run<AppType>(...) needs a keel::App<...>; the T in NotAnApp<T> isn't one");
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
// keep the compose<...> order; a ready component of `first` goes before any other. O(N²).
template <std::size_t N>
constexpr TopologicalOrder<N> topologicalOrder(const Graph<N>& graph, const std::array<bool, N>& first) {
    TopologicalOrder<N> o;
    std::array<std::size_t, N> waitingFor{};  // dependencies not placed yet
    for (std::size_t i = 0; i < N; ++i) {
        for (std::size_t j = 0; j < N; ++j) waitingFor[i] += graph[i][j] ? 1 : 0;
    }
    while (o.count < N) {
        std::size_t next = N;
        for (std::size_t i = 0; i < N && next == N; ++i) {
            if (first[i] && !o.placed[i] && waitingFor[i] == 0) next = i;
        }
        for (std::size_t i = 0; i < N && next == N; ++i) {
            if (!o.placed[i] && waitingFor[i] == 0) next = i;
        }
        if (next == N) break;  // the rest wait on each other
        o.placed[next] = true;
        o.index[o.count++] = next;
        for (std::size_t i = 0; i < N; ++i) {
            if (graph[i][next]) --waitingFor[i];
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

// Asked for each I something refers to, since C++20 can't list a class's bases. Traits only:
// evaluated for every component and referred type. The mistakes come last (`>= notDerived`).
enum class Provision : unsigned char { none, declared, notDerived, inaccessible };
template <class C, class I>
constexpr Provision provisionOf() {
    if constexpr (!couldBeComponent<I>) {
        return Provision::none;
    } else if constexpr (std::is_convertible_v<C*, Provides<I>*>) {
        return std::is_convertible_v<C*, I*> ? Provision::declared : Provision::notDerived;
    } else {
        return hiddenBase<Provides<I>, C> ? Provision::inaccessible : Provision::none;
    }
}
template <class C, class I>
inline constexpr Provision provision = provisionOf<C, I>();

template <class C, class I>
inline constexpr bool providesBase = provision<C, I> == Provision::declared || provision<C, I> == Provision::notDerived;

// Reported per mistaken provider.
template <class C, class I>
inline constexpr bool brokenProvider = provision<C, I> >= Provision::notDerived;
template <class C, class I>
using ProviderFailure = std::conditional_t<provision<C, I> == Provision::inaccessible, InaccessibleBase<C, Provides<I>>,
                                           NotDerivedFromInterface<C, I>>;

// Provides<T> listed by mistake, or a C that can't be used as a T, count too, so that
// InvalidDependency or NotDerivedFromInterface is the one error.
template <class T, class C>
inline constexpr bool isProvider = std::is_same_v<T, C> || providesBase<C, T> || contains<T, ListedOf<C>>;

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

    // Where each component is (layout.hpp): keel::Boot<...>, always (boot or main list), or the
    // options of each choice that contain it (bit o of masks[i][k]).
    using Places = PlacesT;
    static constexpr std::size_t choiceCount = Places::choiceCount;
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
    // The first choice an option of which holds a provider of T (void if none): named in diagnostics.
    template <class T>
    static constexpr std::size_t choiceIndexOf = [] {
        for (std::size_t k = 0; k < choiceCount; ++k) {
            for (std::size_t i = 0; i < size; ++i) {
                if (providers<T>[i] && !always[i] && masks[i][k] != 0) return k;
            }
        }
        return choiceCount;
    }();
    template <class T>
    using ChoiceOf = AtOrVoid<typename Places::Choices, choiceIndexOf<T>>;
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
    static constexpr Row dependents{dependsOn<T, Cs>...};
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

    // For a dependency of C on T: the likely forgotten keel::Provides<T>.
    template <class C, class T>
    static constexpr Row derived{(!std::is_same_v<C, Cs> && !isProvider<T, Cs> && implements<Cs, T>())...};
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
            if constexpr (std::is_same_v<Entry, FirstInvalidOn<Stripped<T>, EntriesOf<C>>>) {
                return Outcome<InvalidDependency<C, Entry>>{};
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
            return Outcome<NotInEveryRun<C, T, ChoiceOf<T>>>{};
        } else {
            return Outcome<Passed>{};
        }
    }
    // No provider of T, or a collection. A component that derives from T without providing it
    // is the likely mistake. A provider of T that lists a collection of T is a cycle, reported as one.
    template <class C, class T, Use use, class Subclass = FirstOr<Derived<C, T>, void>>
    static auto checkAbsent() {
        if constexpr (!std::is_void_v<Subclass>) {
            return Outcome<UndeclaredProvider<C, T, Subclass>>{};
        } else if constexpr (use == Use::required) {
            return Outcome<MissingDependency<C, T>>{};
        } else if constexpr (use == Use::all && providerCount<T> == 0) {
            return Outcome<MissingProvider<C, T>>{};
        } else if constexpr (use == Use::all && !isProvider<T, C> && !boundsFor(providers<T>, index<C>).sure) {
            return Outcome<NotInEveryRun<C, T, ChoiceOf<T>>>{};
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
    static constexpr Row row = rowOf<C>(EntriesOf<C>{});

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

// What one phase runs: steps 0..size()-1, in init order. Step i waits for the earlier steps j
// with waitsFor(i, j); an async step runs on a thread of its own.
struct Steps {
    virtual std::size_t size() const noexcept = 0;
    virtual bool async(std::size_t i) const noexcept = 0;
    virtual bool waitsFor(std::size_t i, std::size_t j) const noexcept = 0;
    virtual std::string_view name(std::size_t i) const noexcept = 0;
    virtual void run(std::size_t i) = 0;  // may throw

protected:
    ~Steps() = default;
};

class Registry {
public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    // count: every component the App can have, options included. Called first.
    void reserve(std::size_t count) {
        components_.assign(count, nullptr);
        timings_.reserve(4 * count);  // see record()
    }
    // Before any component is constructed, so that the map is only read while they are.
    void bind(TypeId id, Binding binding) { bindings_[id].push_back(binding); }
    // Once constructed. position: in the App's init order.
    void add(ComponentBase& component, std::size_t position) noexcept {
        component.state_ = ComponentBase::State::ready;
        components_[position] = &component;
    }
    // Just before it is destroyed.
    void remove(std::size_t position) noexcept { components_[position] = nullptr; }

    // Set only when some component is async: ordered(k, m) is whether the component at
    // position k waits for the one at position m (m < k).
    void setOrdering(bool (*ordered)(std::size_t, std::size_t)) noexcept { ordered_ = ordered; }
    void disableAsync() noexcept { async_ = false; }
    bool ordered(std::size_t k, std::size_t m) const noexcept { return ordered_(k, m); }
    bool anyAsync() const noexcept { return ordered_ != nullptr && async_; }

    // Throws after every thread has finished; the caller rolls back.
    void runSteps(Phase phase, Steps& steps);
    // Before ~Steps, so the components' lookups pass the checks.
    void constructed() noexcept { state_ = State::ready; }

    void start();
    void stop() noexcept;

    // user is empty for the composition root. Providers not built (options not picked) are skipped.
    const Binding* resolve(TypeId id, std::string_view dependency, std::string_view user, bool required) const {
        return resolve(findAll(id), dependency, user, required);
    }
    const Binding* resolve(std::span<const Binding> bindings, std::string_view dependency, std::string_view user,
                           bool required) const;
    // Before constructing user: catches a lookup of its constructor that would still fail.
    void checkNeeds(std::span<const Need> needs, std::string_view user) const {
        for (const Need& need : needs) resolve(need.id, need.name(), user, need.use == Use::required);
    }

    const std::vector<Binding>& findAll(TypeId id) const {
        static const std::vector<Binding> none;
        auto it = bindings_.find(id);
        return it == bindings_.end() ? none : it->second;
    }
    ComponentBase* at(std::size_t position) const noexcept { return components_[position]; }

    std::span<const Timing> timings() const noexcept { return timings_; }

    // May run on several threads at once; appends under timingsMutex_. reserve() made room for
    // every call an App can make (4 per component), so this never allocates, also in noexcept code.
    void record(Phase phase, std::string_view name, std::chrono::steady_clock::time_point begin,
                bool failed) noexcept {
        const auto duration = std::chrono::steady_clock::now() - begin;
        const std::lock_guard lock(timingsMutex_);
        assert(timings_.size() < timings_.capacity());
        if (timings_.size() == timings_.capacity()) return;
        timings_.push_back(
            Timing{name, phase, std::chrono::duration_cast<std::chrono::nanoseconds>(duration), failed});
    }

private:
    // stopped vs ready: same component states, but a stopped app can't be started again.
    enum class State { constructing, ready, starting, started, stopped, failed };

    class Schedule;
    class StartSteps;

    [[noreturn]] void resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const;

    void startOne(ComponentBase& c);
    static bool startsAsync(const ComponentBase& c) noexcept { return c.asyncStart_; }
    void stopAll() noexcept;

    bool (*ordered_)(std::size_t, std::size_t) = nullptr;  // null: no component is async
    bool async_ = true;  // keel::disableAsyncForDebugging

    // Written by the App's constructor (a component's slot by the thread constructing it), then
    // only read, also by several threads at once.
    std::vector<ComponentBase*> components_;  // by position in init order; null if not built
    std::unordered_map<TypeId, std::vector<Binding>> bindings_;  // each in init order

    std::mutex timingsMutex_;
    std::vector<Timing> timings_;  // in the order the calls finished

    // Written only by the driving thread, never while a phase's threads run. Atomic for lookups
    // from threads the components start themselves.
    std::atomic<State> state_ = State::constructing;
};

// The caller's own state is checked first, so a misplaced lookup fails whether or not an
// optional dependency happens to be composed.
inline void ComponentBase::checkCanUse(std::string_view accessor, std::string_view dependency) const {
    if (registry_ == nullptr) {
        throw Error(concat({"keel: ", accessor, "<", dependency,
                            ">() called on a component that an App didn't construct"}));
    }
}

inline void* ComponentBase::lookup(TypeId id, std::string_view dependency, bool required) const {
    checkCanUse(required ? "getComponent" : "findComponent", dependency);
    const Binding* b = registry_->resolve(id, dependency, name_, required);
    return b == nullptr ? nullptr : use(*b, dependency);
}

inline const std::vector<Binding>& ComponentBase::lookupAll(TypeId id, std::string_view dependency) const {
    checkCanUse("getAll", dependency);
    return registry_->findAll(id);
}

// The dependencies are constructed by now, async too (see Registry::Schedule).
inline void* ComponentBase::use(const Binding& b, std::string_view dependency) const {
    ComponentBase* owner = registry_->at(b.position);
    if (owner == nullptr) return nullptr;
    if (owner->state_ == State::constructing) {
        throw Error(concat({"keel: ", name_, " used ", dependency, " before it was constructed"}));
    }
    return b.object(*owner);
}

inline const Binding* Registry::resolve(std::span<const Binding> bindings, std::string_view dependency,
                                        std::string_view user, bool required) const {
    const Binding* found = nullptr;
    std::size_t built = 0;
    for (const Binding& b : bindings) {
        if (components_[b.position] == nullptr) continue;
        found = &b;
        ++built;
    }
    if (built == 1) return found;
    if (built == 0 && !required) return nullptr;
    resolveFailed(bindings, dependency, user);
}

// Checked at compile time; reached only for a component of a choice's option that wasn't picked.
inline void Registry::resolveFailed(std::span<const Binding> bindings, std::string_view dependency,
                                    std::string_view user) const {
    const std::string who = user.empty() ? concat({"keel: getComponent<", dependency, ">()"})
                                         : concat({"keel: ", user, " uses ", dependency});
    std::string names;
    for (const Binding& b : bindings) {
        if (const ComponentBase* c = components_[b.position]) names += concat({names.empty() ? "" : ", ", c->name_});
    }
    if (names.empty()) throw Error(concat({who, ", which is not part of the application"}));
    throw Error(concat({who, ": several providers are built: ", names}));
}

template <class C, class... Args>
C construct(Args&... args) {
    if constexpr (std::is_constructible_v<C, Args&...>) {
        return C(args...);
    } else if constexpr (std::is_default_constructible_v<C>) {
        return C();
    } else {
        static_assert(alwaysFalse<C>,
                      "keel: a component must be constructible from compose()'s arguments or default-constructible");
    }
}

// Room for one C, which may never be constructed (a keel::Choice option that isn't picked).
template <class C>
class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    ~Slot() { destroy(); }

    template <class... Args>
    void build(Args&... args) {
        ::new (static_cast<void*>(bytes_)) C(construct<C>(args...));  // guaranteed elision: no move
        built_ = true;
    }
    void destroy() noexcept {
        if (!built_) return;
        built_ = false;
        get().~C();
    }
    bool built() const noexcept { return built_; }
    C& get() noexcept { return *std::launder(reinterpret_cast<C*>(bytes_)); }

private:
    alignas(C) unsigned char bytes_[sizeof(C)];
    bool built_ = false;
};

template <class List>
struct Storage;
template <class... Sorted>
struct Storage<TypeList<Sorted...>> : Slot<Sorted>... {
    Storage() = default;
    // In reverse order, before the slots' own destructors (which then do nothing).
    ~Storage() { destroyInReverse(static_cast<Slot<Sorted>&>(*this)...); }

    template <class T>
    Slot<T>& slot() noexcept {
        return static_cast<Slot<T>&>(*this);
    }
    template <class T>
    const Slot<T>& slot() const noexcept {
        return static_cast<const Slot<T>&>(*this);
    }
    template <class T>
    T& get() noexcept {
        return slot<T>().get();
    }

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

inline void Registry::stopAll() noexcept {
    for (auto it = components_.rbegin(); it != components_.rend(); ++it) {
        ComponentBase* c = *it;
        if (c == nullptr || c->state_ != ComponentBase::State::started) continue;
        const auto begin = std::chrono::steady_clock::now();
        c->stop();
        record(Phase::stop, c->name_, begin, false);
        c->state_ = ComponentBase::State::ready;
    }
}

// Runs one phase when some component is async (see docs/async.md): one thread per async step,
// the calling thread runs the rest, preferring ready steps an async step waits for.
// status_, error_ and failed_ only under mutex_ (run() reads error_ after joining). A step is
// marked done under mutex_ and starts only after reading its dependencies done under mutex_,
// so a dependency's hook happens-before its dependents'. No deadlock: the graph is acyclic.
class Registry::Schedule {
public:
    Schedule(Registry& registry, Phase phase, Steps& steps)
        : registry_(registry),
          phase_(phase),
          steps_(steps),
          size_(steps.size()),
          async_(size_, 0),
          feedsAsync_(size_, 0),
          dependencies_(size_),
          status_(size_, Status::pending) {
        std::size_t asyncCount = 0;
        for (std::size_t i = 0; i < size_; ++i) {
            async_[i] = steps_.async(i) ? 1 : 0;
            asyncCount += async_[i];
            for (std::size_t j = 0; j < i; ++j) {
                if (steps_.waitsFor(i, j)) dependencies_[i].push_back(j);
            }
        }
        for (std::size_t i = size_; i-- > 0;) {
            if (async_[i] == 0 && feedsAsync_[i] == 0) continue;
            for (std::size_t j : dependencies_[i]) feedsAsync_[j] = 1;
        }
        threads_.reserve(asyncCount);
    }
    Schedule(const Schedule&) = delete;
    Schedule& operator=(const Schedule&) = delete;

    // If run() was left early by its own exception (std::mutex::lock can throw), failed_ tells
    // the waiting threads to give up, then they are joined, so none outlives the phase. After
    // run() returns, every thread has been joined already and setting failed_ changes nothing.
    ~Schedule() {
        {
            const std::lock_guard lock(mutex_);
            failed_ = true;
        }
        changed_.notify_all();
        joinAll();
    }

    void run() {
        for (std::size_t i = 0; i < size_; ++i) {
            if (async_[i] == 0) continue;
            try {
                if (testHooks.beforeThread != nullptr) testHooks.beforeThread();
                threads_.emplace_back([this, i] { runAsync(i); });
            } catch (...) {  // std::system_error: no thread was created
                // Recorded like a call that threw, so that timings() shows the failure.
                registry_.record(phase_, steps_.name(i), std::chrono::steady_clock::now(), true);
                finish(i, std::current_exception());
                break;
            }
        }
        runLocal();
        joinAll();
        if (error_) std::rethrow_exception(error_);
    }

private:
    enum class Status : unsigned char { pending, running, done };

    void runAsync(std::size_t i) {
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [&] { return failed_ || ready(i); });
            if (failed_) return;  // skipped: the phase is over
            status_[i] = Status::running;
        }
        execute(i);
    }

    void runLocal() {
        std::size_t remaining = 0;
        for (std::size_t i = 0; i < size_; ++i) remaining += async_[i] == 0 ? 1 : 0;
        while (remaining > 0) {
            std::size_t next = size_;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] {
                    next = nextLocal();
                    return failed_ || next != size_;
                });
                if (failed_) return;
                status_[next] = Status::running;
            }
            --remaining;
            execute(next);
        }
    }

    void execute(std::size_t i) {
        std::exception_ptr error;
        try {
            steps_.run(i);
        } catch (...) {
            error = std::current_exception();
        }
        finish(i, std::move(error));
    }

    void finish(std::size_t i, std::exception_ptr error) {
        {
            const std::lock_guard lock(mutex_);
            if (error) {  // the status stays `running`
                if (i < errorAt_) {  // the first in init order is rethrown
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
    // With mutex_ held: the first ready step an async step waits for, else the first ready one.
    std::size_t nextLocal() const {
        std::size_t first = size_;
        for (std::size_t i = 0; i < size_; ++i) {
            if (async_[i] != 0 || status_[i] != Status::pending || !ready(i)) continue;
            if (feedsAsync_[i] != 0) return i;
            if (first == size_) first = i;
        }
        return first;
    }

    void joinAll() {
        for (std::thread& t : threads_) {
            if (t.joinable()) t.join();
        }
    }

    Registry& registry_;
    const Phase phase_;
    Steps& steps_;
    const std::size_t size_;
    std::vector<unsigned char> async_;       // constant after construction
    std::vector<unsigned char> feedsAsync_;  // constant after construction
    std::vector<std::vector<std::size_t>> dependencies_;  // constant: per position, earlier ones it waits for
    std::vector<std::thread> threads_;       // used by the calling thread only

    std::mutex mutex_;
    std::condition_variable changed_;  // notified after each step finishes
    std::vector<Status> status_;
    std::exception_ptr error_;
    std::size_t errorAt_ = size_;
    bool failed_ = false;
};

inline void Registry::runSteps(Phase phase, Steps& steps) {
    bool async = false;
    if (anyAsync()) {
        for (std::size_t i = 0; i < steps.size(); ++i) async = async || steps.async(i);
    }
    if (!async) {  // everything on the calling thread, in init order
        for (std::size_t i = 0; i < steps.size(); ++i) steps.run(i);
        return;
    }
    Schedule schedule(*this, phase, steps);
    schedule.run();
}

// start() of every constructed component.
class Registry::StartSteps final : public Steps {
public:
    explicit StartSteps(Registry& registry) : registry_(registry) {
        built_.reserve(registry.components_.size());
        for (std::size_t k = 0; k < registry.components_.size(); ++k) {
            if (registry.components_[k] != nullptr) built_.push_back(k);
        }
    }
    std::size_t size() const noexcept override { return built_.size(); }
    bool async(std::size_t i) const noexcept override { return startsAsync(*registry_.components_[built_[i]]); }
    bool waitsFor(std::size_t i, std::size_t j) const noexcept override {
        return registry_.ordered(built_[i], built_[j]);
    }
    std::string_view name(std::size_t i) const noexcept override { return registry_.components_[built_[i]]->componentName(); }
    void run(std::size_t i) override { registry_.startOne(*registry_.components_[built_[i]]); }

private:
    Registry& registry_;
    std::vector<std::size_t> built_;  // positions
};

inline void Registry::startOne(ComponentBase& c) {
    const auto begin = std::chrono::steady_clock::now();
    try {
        c.start();
    } catch (...) {
        record(Phase::start, c.name_, begin, true);
        throw;  // unchanged
    }
    record(Phase::start, c.name_, begin, false);
    c.state_ = ComponentBase::State::started;
}

inline void Registry::start() {
    switch (state_.load()) {
        case State::ready:
            break;
        case State::constructing:
            throw Error("keel: start() called before the App was constructed");
        case State::starting:
            throw Error("keel: start() called while start() runs");
        case State::started:
        case State::stopped:
            throw Error("keel: start() can be called only once per App (no restart after stop())");
        case State::failed:
            throw Error("keel: start() after a failed start()");
    }
    state_ = State::starting;
    try {
        StartSteps steps(*this);
        runSteps(Phase::start, steps);
    } catch (...) {
        state_ = State::failed;
        stopAll();  // roll back what was started; the App's destructor destroys the components
        throw;
    }
    state_ = State::started;
}

inline void Registry::stop() noexcept {
    if (state_ != State::started) return;
    state_ = State::stopped;
    stopAll();
}

}  // namespace detail

// Defined below; detail::isApp and detail::runApp name it.
template <class... Components>
class App;

namespace detail {

template <class Expansion>
class AppImpl;

// Escapes s for a quoted DOT string (DOT reads \n, \l, \" as escapes).
inline void appendDotEscaped(std::string& out, std::string_view s) {
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
}

// The arrows of one entry of a component's list. Not a template, so a large app's toDot()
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

// Each failed check is one error.
template <class... Cs, class Repeated>
class AppImpl<Expanded<TypeList<Cs...>, Repeated>> {
    using Checks = Analysis<Expanded<TypeList<Cs...>, Repeated>>;
    static constexpr bool wellFormed = Checks::wellFormed;
    using Info = typename Checks::Info;
    // With choices, keel::Boot<...> is constructed first, then the choices are made, then the rest.
    static constexpr bool staged = Info::choiceCount > 0;

    static_assert(sizeof(Report<typename Checks::Outcomes>) > 0);

public:
    /// Constructs every component in dependency order; on a throw, destroys those constructed.
    template <class... Args>
    explicit AppImpl(Args&&... args) {
        constructAll(true, args...);
    }
    /// The same, with every component on the calling thread, in init order (to debug, e.g. a race).
    template <class... Args>
    explicit AppImpl(DisableAsync, Args&&... args) {
        constructAll(false, args...);
    }

    // Without the deleted move, the constructor template would be picked for a move.
    AppImpl(const AppImpl&) = delete;
    AppImpl(AppImpl&&) = delete;
    AppImpl& operator=(const AppImpl&) = delete;
    AppImpl& operator=(AppImpl&&) = delete;

    /// Stops if started, then destroys the components in reverse order.
    ~AppImpl() {
        registry_.stop();
        destroyAll();
    }

    /// Calls start() on every component in dependency order; on a throw, stops those started.
    void start() { registry_.start(); }
    /// Calls stop() on every started component, in reverse order; idempotent.
    void stop() noexcept { registry_.stop(); }

    /// A component, or the one provider of an interface, for the composition root.
    template <class T>
    T& getComponent() {
        constexpr Resolution resolution = resolutionOf<T>();
        // The root may look up a component of an option: it is there if the option was picked.
        using Diagnosis = std::conditional_t<
            resolution == Resolution::broken, typename Info::template RootBroken<T>,
            std::conditional_t<resolution == Resolution::none, NotInApp<T>,
                               std::conditional_t<resolution == Resolution::ambiguous,
                                                  AmbiguousInterface<T, typename Info::template Providers<T>>,
                                                  Passed>>>;
        static_assert(sizeof(Diagnosis) > 0);
        using Provider = FirstOr<typename Info::template Providers<T>, void>;
        if constexpr ((resolution == Resolution::single || resolution == Resolution::partial) &&
                      implements<Provider, T>()) {  // else an error above
            if (T* found = builtProvider<T>(std::make_index_sequence<Info::template providerCount<T>>{})) {
                return *found;
            }
            throw Error(concat({"keel: getComponent<", typeName<T>(),
                                ">(): not part of this run (it is in an option that wasn't picked)"}));
        } else {
            throw Error("keel: unreachable");
        }
    }

    /// Component names in init order, known at compile time (every option included).
    static constexpr std::array<std::string_view, Info::size> initOrder() noexcept {
        return namesOf(typename Info::Sorted{});
    }

    /// How long each lifecycle step took (constructor, start, stop, destructor), in the order they finished.
    std::span<const Timing> timings() const noexcept { return registry_.timings(); }

    /// The dependency graph in Graphviz DOT format.
    std::string toDot() const {
        std::string out = "digraph keel {\n  rankdir=LR;\n  node [shape=box];\n";
        std::vector<std::string> interfaces(Info::size);  // per node: "\nprovides I", ...
        forEachReferred([&interfaces]<class T>() {
            dotInterfaces<T>(interfaces, std::make_index_sequence<Info::template providerCount<T>>{});
        });
        dotNodes(out, interfaces, std::make_index_sequence<Info::size>{});
        dotEdges(out, std::make_index_sequence<Info::size>{});
        return out + "}\n";
    }

protected:
    template <class Self, class Fn>
    static decltype(auto) runWith(Self& self, Fn&& fn) {
        Registry& registry = static_cast<AppImpl&>(self).registry_;
        struct Shutdown {
            Registry& registry;
            ~Shutdown() { registry.stop(); }
        } shutdown{registry};
        return call(self, registry, std::forward<Fn>(fn));
    }

    // One mistake gives exactly one error: a run diagnostic, or the compiler's own inside a
    // generic callable. A member function's target is resolved before start().
    template <class Self, class Fn>
    static decltype(auto) call([[maybe_unused]] Self& self, Registry& registry, Fn&& fn) {
        using F = std::remove_cvref_t<Fn>;
        if constexpr (std::is_member_function_pointer_v<F>) {
            return callMember<typename MemberOf<F>::type, F>(self, registry, fn);
        } else if constexpr (std::is_invocable_v<Fn>) {
            registry.start();
            if constexpr (std::is_invocable_v<Fn, Self&>) {
                return std::forward<Fn>(fn)(self);
            } else {
                return std::forward<Fn>(fn)();
            }
        } else if constexpr (std::is_class_v<F> && !hasPlainCallOperator<F>) {
            // A generic lambda is called with the App directly, so an error in its body is reported
            // once by the compiler instead of turning into "not callable".
            registry.start();
            return std::forward<Fn>(fn)(self);
        } else if constexpr (std::is_invocable_v<Fn, Self&>) {
            registry.start();
            return std::forward<Fn>(fn)(self);
        } else {
            return RunNotCallable<Fn>{};
        }
    }
    // C is a component, or an interface (Provides<C>). The diagnostics name template parameters,
    // not local aliases, which MSVC would print by their own names.
    template <class C, class F, class Self>
    static decltype(auto) callMember([[maybe_unused]] Self& self, Registry& registry, [[maybe_unused]] F fn) {
        constexpr Resolution resolution = resolutionOf<C>();
        if constexpr (resolution == Resolution::broken) {
            // A provider of C that can't be used as one, reported here or by compose<...>.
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
            C& target = self.template getComponent<C>();
            registry.start();
            return (target.*fn)();
        }
    }

private:
    // One mistake, one error: an invalid compose<...> list is reported there, not by a lookup.
    template <class T>
    static constexpr Resolution resolutionOf() {
        if constexpr (wellFormed) {
            return Info::template resolution<T>;
        } else {
            return Resolution::single;
        }
    }

    template <class... Args>
    void constructAll(bool async, Args&... args) {
        registry_.reserve(Info::size);
        if (!async) registry_.disableAsync();
        if constexpr (anyAsync(typename Info::Sorted{})) registry_.setOrdering(&ordered);
        forEachReferred([this]<class T>() {
            this->template bindProviders<T>(std::make_index_sequence<Info::template providerCount<T>>{});
        });
        Arguments<Args...> arguments{{args...}};
        try {
            constructStage(staged, constructors<Args...>.data(), &arguments);  // keel::Boot<...>, or everything
            if constexpr (staged) {
                if constexpr (Checks::ok) pickEach(std::make_index_sequence<Info::choiceCount>{});
                constructStage(false, constructors<Args...>.data(), &arguments);
            }
        } catch (...) {
            destroyAll();
            throw;
        }
        registry_.constructed();
    }

    // The constructor's arguments, for every component constructible from them.
    template <class... Args>
    struct Arguments {
        std::tuple<Args&...> args;
    };
    using Constructor = void (*)(AppImpl&, void* arguments);
    template <class C, class... Args>
    static void constructAt(AppImpl& app, void* arguments) {
        std::apply([&app](auto&... a) { app.constructOne<C>(a...); }, static_cast<Arguments<Args...>*>(arguments)->args);
    }
    template <class... Args, class... Sorted>
    static constexpr std::array<Constructor, sizeof...(Sorted)> constructorsOf(TypeList<Sorted...>) noexcept {
        return {&constructAt<Sorted, Args...>...};
    }
    template <class... Args>
    static constexpr std::array<Constructor, Info::size> constructors = constructorsOf<Args...>(typename Info::Sorted{});

    template <class C, class... Args>
    void constructOne(Args&... args) {
        constexpr std::string_view name = typeName<C>();
        registry_.checkNeeds(Needs<C>::table, name);
        Slot<C>& slot = storage_.template slot<C>();
        const Joining self{&registry_, name, hasAsyncStart<C>};
        const auto begin = std::chrono::steady_clock::now();
        joining = &self;
        try {
            slot.build(args...);
        } catch (...) {
            joining = nullptr;
            registry_.record(Phase::init, name, begin, true);
            throw;  // unchanged
        }
        joining = nullptr;
        registry_.record(Phase::init, name, begin, false);
        registry_.add(slot.get(), positionOf<C>);
    }

    // The components of one stage: keel::Boot<...> (bootOnly), or the rest: what's always there,
    // and the members of the options picked.
    class Stage final : public Steps {
    public:
        Stage(AppImpl& app, bool bootOnly, const Constructor* constructors, void* arguments)
            : app_(app), constructors_(constructors), arguments_(arguments) {
            positions_.reserve(Info::size);
            for (std::size_t k = 0; k < Info::size; ++k) {
                if (app.inStage(k, bootOnly)) positions_.push_back(k);
            }
        }
        std::size_t size() const noexcept override { return positions_.size(); }
        bool async(std::size_t i) const noexcept override { return asyncInitAt[positions_[i]]; }
        bool waitsFor(std::size_t i, std::size_t j) const noexcept override {
            return ordered(positions_[i], positions_[j]);
        }
        std::string_view name(std::size_t i) const noexcept override { return names[positions_[i]]; }
        void run(std::size_t i) override { constructors_[positions_[i]](app_, arguments_); }

    private:
        AppImpl& app_;
        const Constructor* constructors_;
        void* arguments_;
        std::vector<std::size_t> positions_;
    };
    void constructStage(bool bootOnly, const Constructor* constructors, void* arguments) {
        Stage stage(*this, bootOnly, constructors, arguments);
        registry_.runSteps(Phase::init, stage);
    }
    bool inStage(std::size_t k, bool bootOnly) const noexcept {
        const std::size_t i = indexAt[k];
        const bool in = bootOnly ? Info::boot[i] : !staged || !Info::boot[i];
        return in && present(i);
    }
    // After the choices: in the main list or keel::Boot<...>, or in an option that was picked.
    bool present(std::size_t i) const noexcept {
        if (Info::always[i]) return true;
        for (std::size_t k = 0; k < Info::choiceCount; ++k) {
            if (((Info::masks[i][k] >> picks_[k]) & 1) != 0) return true;
        }
        return false;
    }

    // In reverse init order; each one's lookups still find its dependencies.
    void destroyAll() noexcept {
        for (std::size_t k = Info::size; k-- > 0;) destroyers[k](*this);
    }
    template <class C>
    static void destroyAt(AppImpl& app) noexcept {
        Slot<C>& slot = app.storage_.template slot<C>();
        if (!slot.built()) return;
        app.registry_.remove(positionOf<C>);
        const auto begin = std::chrono::steady_clock::now();
        slot.destroy();
        app.registry_.record(Phase::deinit, typeName<C>(), begin, false);
    }
    template <class... Sorted>
    static constexpr std::array<void (*)(AppImpl&) noexcept, sizeof...(Sorted)> destroyersOf(TypeList<Sorted...>) noexcept {
        return {&destroyAt<Sorted>...};
    }
    static constexpr std::array<void (*)(AppImpl&) noexcept, Info::size> destroyers =
        destroyersOf(typename Info::Sorted{});

    // Per position in init order: the component's index in the compose<...> list, and its traits.
    template <class... Sorted>
    static constexpr std::array<std::size_t, sizeof...(Sorted)> indicesOf(TypeList<Sorted...>) noexcept {
        return {Info::template index<Sorted>...};
    }
    static constexpr std::array<std::size_t, Info::size> indexAt = indicesOf(typename Info::Sorted{});
    template <class... Sorted>
    static constexpr std::array<bool, sizeof...(Sorted)> asyncInitOf(TypeList<Sorted...>) noexcept {
        return {hasAsyncInit<Sorted>...};
    }
    static constexpr std::array<bool, Info::size> asyncInitAt = asyncInitOf(typename Info::Sorted{});
    static constexpr std::array<std::string_view, Info::size> names = initOrder();
    template <class C>
    static constexpr std::size_t positionOf = [] {
        std::size_t k = 0;
        while (k < Info::size && indexAt[k] != Info::template index<C>) ++k;
        return k;
    }();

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
        return storage_.template get<typename Info::template At<Info::template providersInOrder<T>[0]>>();
    }

    template <class T, std::size_t... Js>
    T* builtProvider(std::index_sequence<Js...>) {
        T* found = nullptr;
        ((found = found != nullptr ? found : builtAs<T, typename Info::template At<Info::template providersInOrder<T>[Js]>>()),
         ...);
        return found;
    }
    template <class T, class C>
    T* builtAs() {
        if constexpr (implements<C, T>()) {
            Slot<C>& slot = storage_.template slot<C>();
            if (slot.built()) return static_cast<T*>(&slot.get());
        }
        return nullptr;
    }

    // Calls visit.template operator()<T>() once per type a component depends on.
    template <class Visit>
    static void forEachReferred(Visit&& visit) {
        std::vector<TypeId> seen;
        referredBy(visit, seen, typename Info::Sorted{});
    }
    template <class Visit, class... Sorted>
    static void referredBy(Visit& visit, std::vector<TypeId>& seen, TypeList<Sorted...>) {
        (referredIn(visit, seen, EntriesOf<Sorted>{}), ...);
    }
    template <class Visit, class... Entries>
    static void referredIn(Visit& visit, std::vector<TypeId>& seen, TypeList<Entries...>) {
        (referredAt<typename Split<Entries>::target, validEntry<Entries>>(visit, seen), ...);
    }
    // One instantiation per type, not per entry (T, Optional<T>, ... name the same T).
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

    // A provider that can't be used as a T is a compile error, and not bound. Bound before any
    // component is constructed; a lookup skips those not built.
    template <class T, std::size_t... Js>
    void bindProviders(std::index_sequence<Js...>) {
        (bindProvider<T, typename Info::template At<Info::template providersInOrder<T>[Js]>>(), ...);
    }
    template <class T, class C>
    void bindProvider() {
        if constexpr (implements<C, T>()) registry_.bind(typeId<T>(), Binding{positionOf<C>, &objectAs<C, T>});
    }
    template <class C, class T>
    static void* objectAs(ComponentBase& c) noexcept {
        return static_cast<void*>(static_cast<T*>(static_cast<C*>(&c)));
    }

    template <class... Sorted>
    static constexpr bool anyAsync(TypeList<Sorted...>) noexcept {
        return ((hasAsyncInit<Sorted> || hasAsyncStart<Sorted>) || ...);
    }
    // The ordering edges by position in init order: what the async scheduler waits for.
    static bool ordered(std::size_t k, std::size_t m) noexcept { return Info::graph[indexAt[k]][indexAt[m]]; }

    template <class... Sorted>
    static constexpr std::array<std::string_view, sizeof...(Sorted)> namesOf(TypeList<Sorted...>) noexcept {
        return {typeName<Sorted>()...};
    }

    // Node n<i> is the i-th component of the compose<...> list; written in init order (Ks).
    template <std::size_t... Ks>
    void dotNodes(std::string& out, const std::vector<std::string>& interfaces, std::index_sequence<Ks...>) const {
        (dotNode<typename Info::template At<Info::order.index[Ks]>>(out, Info::order.index[Ks],
                                                                    interfaces[Info::order.index[Ks]]),
         ...);
    }
    template <class C>
    void dotNode(std::string& out, std::size_t i, std::string_view interfaces) const {
        out += concat({"  n", std::to_string(i), " [label=\""});
        appendDotEscaped(out, typeName<C>());
        out += interfaces;
        if (Info::boot[i]) out += "\\nboot";
        dotOptionOf(out, i, std::make_index_sequence<Info::choiceCount>{});
        if constexpr (hasAsyncInit<C>) out += "\\nasync init";
        if constexpr (hasAsyncStart<C>) out += "\\nasync start";
        const bool notPicked = !storage_.template slot<C>().built();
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
        (dotInterface<T, Info::template providersInOrder<T>[Js]>(interfaces), ...);
    }
    template <class T, std::size_t i>
    static void dotInterface(std::vector<std::string>& interfaces) {
        using C = typename Info::template At<i>;
        // A component that provides itself shows nothing.
        if constexpr (!std::is_same_v<C, T> && implements<C, T>()) {
            interfaces[i] += "\\nprovides ";
            appendDotEscaped(interfaces[i], typeName<T>());
        }
    }

    template <std::size_t... Ks>
    static void dotEdges(std::string& out, std::index_sequence<Ks...>) {
        (dotEdgesOf<typename Info::template At<Info::order.index[Ks]>>(
             out, Info::order.index[Ks], EntriesOf<typename Info::template At<Info::order.index[Ks]>>{}),
         ...);
    }
    template <class C, class... Entries>
    static void dotEdgesOf([[maybe_unused]] std::string& out, [[maybe_unused]] std::size_t from,
                           TypeList<Entries...>) {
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

    Registry registry_;  // declared first: outlives the components
    Storage<typename Info::Sorted> storage_;
    std::array<std::size_t, Info::choiceCount> picks_{};  // per choice, the option picked
};

template <class T>
inline constexpr bool isApp = false;
template <class... Cs>
inline constexpr bool isApp<App<Cs...>> = true;

template <class AppType, class Fn, class... Args>
auto runApp(Fn&& fn, Args&&... args) {
    if constexpr (!isApp<AppType>) {
        return NotAnApp<AppType>{};
    } else {
        AppType app(std::forward<Args>(args)...);
        return app.run(std::forward<Fn>(fn));
    }
}

}  // namespace detail

/// A statically composed application.
template <class... Components>
class App : public detail::AppImpl<detail::ExpandBundles<Components...>> {
    using Base = detail::AppImpl<detail::ExpandBundles<Components...>>;

public:
    using Base::Base;

    /// Runs start(), fn and stop(); returns what fn returns. The destructor destroys the components.
    template <class Fn>
    decltype(auto) run(Fn&& fn) {
        return Base::runWith(*this, std::forward<Fn>(fn));
    }
    // So that run(&C::f) picks the overload of f that takes no arguments.
    template <class R, class C>
    decltype(auto) run(R (C::*fn)()) {
        return Base::runWith(*this, fn);
    }
    template <class R, class C>
    decltype(auto) run(R (C::*fn)() const) {
        return Base::runWith(*this, fn);
    }
};

/// Constructs a keel::App (every component); components constructible from args receive them.
template <class... Components, class... Args>
App<Components...> compose(Args&&... args) {
    return App<Components...>(std::forward<Args>(args)...);
}

/// Whether compose<Components...> would pass the compile-time checks; never a compile error.
template <class... Components>
inline constexpr bool isValid = detail::Analysis<detail::ExpandBundles<Components...>>::ok;

/// true, or the compile error compose<Components...> would give.
template <class... Components>
inline constexpr bool requireValid = sizeof(App<Components...>) > 0;

/// Constructs AppType from args, runs it and destroys it; returns fn's result by value.
template <class AppType, class Fn, class... Args>
auto run(Fn&& fn, Args&&... args) {
    return detail::runApp<AppType>(std::forward<Fn>(fn), std::forward<Args>(args)...);
}
// So that run(&C::f) picks the overload of f that takes no arguments.
template <class AppType, class R, class C, class... Args>
auto run(R (C::*fn)(), Args&&... args) {
    return detail::runApp<AppType>(fn, std::forward<Args>(args)...);
}
template <class AppType, class R, class C, class... Args>
auto run(R (C::*fn)() const, Args&&... args) {
    return detail::runApp<AppType>(fn, std::forward<Args>(args)...);
}

}  // namespace keel
