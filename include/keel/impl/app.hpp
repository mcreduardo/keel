// keel::App, compose, isValid, requireValid and run. See docs/reference.md.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "introspection.hpp"
#include "type_list.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "layout.hpp"
#include "component.hpp"
#include "component_info.hpp"
#include "diagnostics.hpp"
#include "composition.hpp"
#include "analysis.hpp"
#include "registry.hpp"
#include "storage.hpp"
#include "lifecycle.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <tuple>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace keel {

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
