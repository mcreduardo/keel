// keel::composition, keel::app, is_valid, require_valid, run and keel::testing. See docs/reference.md.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "markers.hpp"
#include "introspection.hpp"
#include "type_list.hpp"
#include "type_name.hpp"
#include "lists.hpp"
#include "declarations.hpp"
#include "layout.hpp"
#include "component_info.hpp"
#include "diagnostics.hpp"
#include "composition.hpp"
#include "analysis.hpp"
#include "storage.hpp"
#include "lifecycle.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace keel {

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

}  // namespace keel
