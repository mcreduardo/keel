// The compile-time diagnostics: one class template per mistake, and Passed.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "type_list.hpp"

#include <array>
#include <cstddef>
#include <iterator>
#include <tuple>
#include <type_traits>
#include <utility>

namespace keel {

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

}  // namespace detail

}  // namespace keel
