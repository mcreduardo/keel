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
#include <cstddef>
#include <memory>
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
    // With choices, keel::Boot<...> is built in the constructor, the rest in init(), after the choices.
    static constexpr bool staged = Info::choiceCount > 0;

    static_assert(sizeof(Report<typename Checks::Outcomes>) > 0);

public:
    template <class... Args>
    explicit AppImpl(Args&&... args) {
        registry_.reserve(Info::size);
        // In dependency order; ~Storage undoes it on a throw.
        buildStage<staged>(typename Info::Sorted{}, args...);
        if constexpr (staged) {
            late_ = std::make_unique<LateStageWith<Args...>>(std::forward<Args>(args)...);
            registry_.setLateStage(&buildLate, this);
        }
        if constexpr (anyAsync(typename Info::Sorted{})) registry_.setOrdering(&ordered);
    }

    // Without the deleted move, the constructor template would be picked for a move.
    AppImpl(const AppImpl&) = delete;
    AppImpl(AppImpl&&) = delete;
    AppImpl& operator=(const AppImpl&) = delete;
    AppImpl& operator=(AppImpl&&) = delete;

    ~AppImpl() { registry_.deinit(); }

    /// Calls init() in dependency order: keel::Boot<...>, the choices, then the rest; rolls back on failure.
    void init() { registry_.init(); }
    /// Runs every component on the calling thread, in init order (to debug, e.g. a race); before init().
    void disableAsyncForDebugging() { registry_.disableAsync(); }
    /// Calls start() on every built component in dependency order; rolls back on failure.
    void start() { registry_.start(); }
    /// Calls stop() on every started component, in reverse order.
    void stop() noexcept { registry_.stop(); }
    /// Stops if started, then calls deinit() on every component in reverse order; idempotent.
    void deinit() noexcept { registry_.deinit(); }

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
            if (staged && !picked_) {
                throw Error(concat({"keel: getComponent<", typeName<T>(),
                                    ">(): built by init(), after the choices; call it after init()"}));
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

    /// How long each lifecycle call took, in the order the calls finished.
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
        registry.init();
        struct Shutdown {
            Registry& registry;
            ~Shutdown() { registry.deinit(); }  // stops first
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

    // Builds, adds and binds keel::Boot<...> (bootOnly), or the rest: what's always there, and
    // the members of the options picked.
    template <bool bootOnly, class... Sorted, class... Args>
    void buildStage(TypeList<Sorted...>, Args&... args) {
        (buildOne<Sorted, bootOnly>(args...), ...);
        forEachReferred([&]<class T>() {
            bindProviders<T, bootOnly>(std::make_index_sequence<Info::template providerCount<T>>{});
        });
    }
    template <class C>
    static constexpr std::size_t positionOf = [] {
        std::size_t k = 0;
        while (k < Info::size && Info::order.index[k] != Info::template index<C>) ++k;  // size: on a cycle
        return k;
    }();
    template <class C, bool bootOnly>
    static constexpr bool inStage = bootOnly ? Info::boot[Info::template index<C>]
                                             : !staged || !Info::boot[Info::template index<C>];
    template <class C, bool bootOnly, class... Args>
    void buildOne(Args&... args) {
        if constexpr (inStage<C, bootOnly>) {
            if (!present(Info::template index<C>)) return;
            Slot<C>& slot = storage_.template slot<C>();
            slot.build(args...);
            registry_.add(slot.get(), positionOf<C>);
        }
    }
    // After the choices: in the main list or keel::Boot<...>, or in an option that was picked.
    bool present(std::size_t i) const noexcept {
        if (Info::always[i]) return true;
        for (std::size_t k = 0; k < Info::choiceCount; ++k) {
            if (((Info::masks[i][k] >> picks_[k]) & 1) != 0) return true;
        }
        return false;
    }

    // The arguments, kept for the components init() builds: lvalues by reference, rvalues by value.
    struct LateStage {
        virtual ~LateStage() = default;
        virtual void build(AppImpl& app) = 0;
    };
    template <class... Args>
    struct LateStageWith final : LateStage {
        template <class... Forwarded>
        explicit LateStageWith(Forwarded&&... forwarded) : args(std::forward<Forwarded>(forwarded)...) {}
        void build(AppImpl& app) override {
            std::apply([&app](auto&... a) { app.buildRest(a...); }, args);
        }
        std::tuple<Args...> args;
    };
    static void buildLate(void* self) {
        AppImpl& app = *static_cast<AppImpl*>(self);
        app.late_->build(app);
    }
    template <class... Args>
    void buildRest(Args&... args) {
        if constexpr (Checks::ok) pickEach(std::make_index_sequence<Info::choiceCount>{});
        picked_ = true;
        buildStage<false>(typename Info::Sorted{}, args...);
    }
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

    // A provider that can't be used as a T is a compile error, and not bound. Only built ones are.
    template <class T, bool bootOnly, std::size_t... Js>
    void bindProviders(std::index_sequence<Js...>) {
        (bindProvider<T, typename Info::template At<Info::template providersInOrder<T>[Js]>, bootOnly>(), ...);
    }
    template <class T, class C, bool bootOnly>
    void bindProvider() {
        if constexpr (implements<C, T>() && inStage<C, bootOnly>) {
            Slot<C>& slot = storage_.template slot<C>();
            if (!slot.built()) return;
            C& component = slot.get();
            registry_.bind(typeId<T>(), Binding{&static_cast<ComponentBase&>(component),
                                                static_cast<void*>(static_cast<T*>(&component))});
        }
    }

    template <class... Sorted>
    static constexpr bool anyAsync(TypeList<Sorted...>) noexcept {
        return ((hasAsyncInit<Sorted> || hasAsyncStart<Sorted>) || ...);
    }
    // The ordering edges by position in init order: what the async scheduler waits for.
    static bool ordered(std::size_t k, std::size_t m) noexcept {
        return Info::graph[Info::order.index[k]][Info::order.index[m]];
    }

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
        const bool notPicked = picked_ && !storage_.template slot<C>().built();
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
    std::unique_ptr<LateStage> late_;  // with choices: builds the rest in init(); outlives what it built
    Storage<typename Info::Sorted> storage_;
    std::array<std::size_t, Info::choiceCount> picks_{};  // per choice, the option picked
    bool picked_ = false;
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

    /// Runs init(), start(), fn, stop() and deinit(); returns what fn returns.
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

/// Constructs a keel::App; components constructible from args receive them.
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

/// Constructs AppType from args and runs it; returns fn's result by value.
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
