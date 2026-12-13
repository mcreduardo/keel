# Changelog

All notable changes to keel are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html); before 1.0, a new minor version
may change the API.

## 0.3.0 – Unreleased

A new API. Components are plain classes: no base class, no getters, no hooks to override.
Every public name is lowercase. Nothing of the 0.2 API remains; the porting notes below map
each part.

### Changed (breaking)

- **Declaring a component.** `keel::Component<...>` is removed. A component declares nested
  aliases, each of its own kind, all optional:
  `using dependencies = keel::uses<...>;`, `using ordering = keel::after<...>;`,
  `using provides = keel::implements<...>;`, `using lifecycle = keel::stages<...>;`.
- **The declaration is the constructor's parameter.** A class with `dependencies` is
  constructed as `explicit C(dependencies d)` and reads `d.get<T>()` (`T&`), `d.find<T>()`
  (`T*`, for `keel::optional<T>`) and `d.all<I>()` (`std::span<I* const>`, for
  `keel::all<I>` and `keel::optional<keel::all<I>>`). `getComponent`, `findComponent` and
  `getAll` are removed. The wrong accessor, or one for an undeclared type, is a
  `static_assert` naming the right one. `keel::uses<...>` is constructible from one value
  per entry, so a test constructs a component without keel: `C c({fakeA, nullptr, {}});`.
- **The constructor is init, the destructor is deinit.** `init()` and `deinit()` are
  removed. keel constructs each component after its dependencies and destroys it before
  them; the dependencies are usable in both.
- **Ordering has its own declaration.** `keel::After<T>` in the dependency list becomes
  `using ordering = keel::after<T>;` (entries `T` and `keel::all<I>`). `keel::after<...>`
  inside `keel::uses<...>` is `OrderingInUses<C, keel::after<...>>` where `C` is composed.
- **Interfaces.** `public keel::Provides<I>` becomes `using provides = keel::implements<I...>;`;
  the class must still derive from each `I` publicly, now checked for every composed
  component (`NotDerivedFromInterface`), whether or not anything refers to `I`.
- **Stages.** `start()` and `stop()` are no longer virtual hooks of a base class. A stage is
  a type with a `name`, `up(c)` and `noexcept` `down(c)`; `keel::start_stop` calls `start()`
  and `stop() noexcept`. Stages are opt-in: a component takes part in those its `lifecycle`
  lists. The app lists its stages, in order, as its second template argument
  (`keel::stages<keel::start_stop>` by default). Every component is constructed before any
  stage comes up; stages come up in the app's order and go down in reverse; within a stage
  a component comes up after its dependencies, transitively. If a stage fails to come up,
  the components that finished it are brought down for it first (strong guarantee per
  stage).
- **Threads are an execution policy.** `keel::AsyncInit` and `keel::AsyncStart` are removed.
  The app's third template argument is `keel::sequential` (default),
  `keel::own_thread<C...>` (each listed component's whole life on a thread of its own) or
  `keel::parallel` (constructors and `up` of independent components at the same time;
  `down` and destructors on the calling thread, in reverse).
- **Compositions and apps.** `keel::compose<...>(args...)` and `keel::App<...>` are removed.
  An application is `keel::app<keel::composition<...>, Lifecycle, Policy>`.
  `Composition::result()` gives the graph as `constexpr` data.
- **No constructor arguments.** Arguments are no longer passed to every component that
  accepts them. An object from `main()` (the command line, a settings struct) is listed as
  `keel::external<T>` and passed to the app's constructor by reference; components depend
  on it like on any component.
- **Running.** `App::start()` and `App::stop()` are removed. `app.run(fn)` brings every
  stage up, calls `fn`, brings every stage down; once per app. `keel::run<AppType>(fn,
  externals...)` constructs, runs and destroys. One stage at a time, for tests:
  `keel::testing::up<S>(app)` and `keel::testing::down<S>(app)`.
- **Runtime decisions.** `keel::Conditional`, `keel::Alternative<I>` and `enabled()` are
  replaced by `keel::boot<...>` and `keel::choice<...>`: configuration picks options before
  they are built. A choice defines `static selection choose(const T&...)` (each `T` a boot
  component or an external) returning `select<Option>()`; options are components,
  `keel::bundle<...>` or `keel::none`.
- **Renamed** (lowercase): `Optional` → `optional`, `All` → `all`, `Bundle` → `bundle`,
  `Error` → `error`, `Timing` → `timing`, `isValid` → `is_valid`, `requireValid` →
  `require_valid`, `typeName` → `type_name`, `toString` → `to_string`,
  `disableAsyncForDebugging` → `disable_async_for_debugging`, `getComponent` (on the app)
  → `get`, `initOrder` → `init_order`, `toDot` → `to_dot`.
- `keel::is_valid` and `keel::require_valid` take a composition and a lifecycle
  (`keel::is_valid<keel::composition<...>, keel::stages<...>>`) instead of a list.
- `keel::Phase` becomes `keel::step` (`construct`, `up`, `down`, `destroy`); `keel::timing`
  gains `stage`, the stage's name for `up` and `down`.
- `app.find<T>()` returns `nullptr` for a component that isn't built; `app.get<T>()` throws
  `keel::error`.
- The diagnostics keep their CamelCase names. Removed: `InaccessibleBase`,
  `MixedProviders`, `OnlyConditionalProviders`, `RequiredConditional`,
  `AlternativeNotConditional`, `ProvidesAndAlternative`, `RunTargetConditional`.
- `examples/compile_errors.cpp` has 49 cases, renumbered.
- Ties in the construction order: the earliest listed component that is ready goes first
  (deterministic, but not the order of the list). Under `own_thread` and `parallel`, the
  calling thread takes its steps in construction order.
- A nested `dependencies`, `ordering`, `provides` or `lifecycle` alias must be the kind
  itself, not a class derived from it (`WrongDeclaration`); deriving is for the traits.
- `CannotDoStage` also covers a stage whose `down` isn't `noexcept`.
- `BadChoose`: each parameter of `choose()` must be a `const` reference.
- A dependency on a choice (`keel::uses<Choice>`, `keel::optional<Choice>`,
  `keel::after<Choice>`) is `InvalidDependency`; a choice listed twice is
  `DuplicateComponent<Choice>`.
- `keel::named<T, "name">` without `T(dependencies, std::string_view)` is
  `ConstructorMismatch<keel::named<T, ...>, ...>` (and `is_valid` is false); a `T` without
  a `dependencies` alias takes `keel::uses<>`.
- More than 64 stages is `TooManyStages<>`, part of the checks (`is_valid` sees it); more
  than 64 options is `TooManyOptions<Choice>`. Both were unnamed `static_assert`s.
- `timings()` reserves room for one pass through every step; up and down cycles through
  `keel::testing` may grow it, so a span from an earlier call may be invalidated.
- `keel::testing::up<S>` after `run()` throws `keel::error`.

### Added

- `keel::uses`, `keel::after`, `keel::implements`, `keel::stages`, `keel::start_stop`.
- The traits `keel::dependencies<C>`, `keel::ordering<C>`, `keel::provides<C>` and
  `keel::lifecycle<C>`, for classes that can't declare anything themselves. A class whose
  `keel::dependencies<C>` is specialized takes plain constructor parameters (a looser
  check).
- The concept `keel::component<C>`.
- `keel::composition<...>`, `keel::app<...>`, `keel::external<T>`, `keel::boot<...>`,
  `keel::choice<...>`, `keel::none`.
- Execution policies `keel::sequential`, `keel::own_thread<...>`, `keel::parallel`.
- `keel::testing::up<S>` and `keel::testing::down<S>`.
- `Composition::result()`: `keel::graph<N, E>` with `keel::node`, `keel::edge` and
  `keel::edge_kind`.
- `app.find<T>()`.
- `keel::named<T, "name">` (with `keel::fixed_string`): several instances of one class,
  each its own type. A utility built on the public declarations.
- `to_dot()` marks externals (`external`) and `own_thread` components (`own thread`).
- Diagnostics: `WrongDeclaration`, `ConstructorMismatch`, `ThrowingDestructor`,
  `DuplicateDependency`, `StageNotInApp`, `CannotDoStage`, `UndeclaredLifecycle`,
  `OwnThreadNotComposed`, `ExternalsMismatch`, `NotInEveryRun`, `BootDependsOnMain`,
  `BootNotNeeded`, `BootListedTwice`, `BadChoose`, `ChooseReadsOutsideBoot`,
  `InvalidOption`, `ListedAndOption`, `RunTargetNotInEveryRun`, `MisplacedChoice` (a choice
  in an option, in `keel::boot<...>`, or derived from non-publicly: choices don't nest),
  `EmptyChoice`, `TooManyOptions`, `DuplicateStage`, `NotAStage`, `TooManyStages`.
- Examples `stages.cpp` and `named.cpp`.

### Porting from 0.2

| 0.2 | 0.3 |
|---|---|
| `class C : public keel::Component<A, keel::Optional<B>, keel::After<X>>` | `class C { using dependencies = keel::uses<A, keel::optional<B>>; using ordering = keel::after<X>; ... }` |
| `A& a_ = getComponent<A>();` | `explicit C(dependencies d) : a_(d.get<A>()) {}` |
| `findComponent<B>()`, `getAll<I>()` | `d.find<B>()`, `d.all<I>()` (a span) |
| `public keel::Provides<I>, public I` | `public I` and `using provides = keel::implements<I>;` |
| `void start() override; void stop() noexcept override;` | `using lifecycle = keel::stages<keel::start_stop>;` and plain `start()`/`stop() noexcept` |
| `init()` / `deinit()` | the constructor / the destructor |
| `public keel::AsyncInit` | `keel::app<..., keel::own_thread<C>>` or `keel::parallel` |
| `keel::compose<Cs...>(argc, argv)` | `keel::app<keel::composition<keel::external<CliArgs>, Cs...>> app(args);` |
| `app.start(); ...; app.stop();` | `app.run(fn)` |
| `keel::Conditional`, `keel::Alternative<I>` | options of a `keel::choice<...>` |

## 0.2.0 – 2026-11-10

### Added

- `keel::After<keel::All<I>>`: ordering only, after every provider of `I` (possibly none).
  Accessors on it are compile errors, as on `keel::After<T>`. It was `InvalidDependency`.

### Changed

- On MSVC, most compile errors now show the real types (`MissingDependency<Server, Logger>`)
  instead of internal aliases.
- `App::setAsync(false)` is `App::disableAsyncForDebugging()`. There is no way to turn async
  back on (it is the default); after `init()` it throws
  `keel: disableAsyncForDebugging() must be called before init()`.
- Merged diagnostics (what compiles is unchanged; one error per mistake as before):
  - `InvalidDependency<C, Entry>` now also covers what were `ProvidesAsDependency`,
    `AlternativeAsDependency`, `AsyncAsDependency`, `MisplacedAsync`, `BundleAsDependency`,
    `MisnestedAll`, and listing `keel::Provides<I>`, `keel::Alternative<I>`,
    `keel::AsyncInit` or `keel::AsyncStart` twice (one error per type an entry is about).
  - `InaccessibleProvides<C, I>`, `InaccessibleAlternative<C, I>`, `InaccessibleConditional<C>`
    and `InaccessibleAsync<C>` → `InaccessibleBase<C, Base>` (Base is `keel::Provides<I>`,
    `keel::Alternative<I>`, `keel::Conditional`, `keel::AsyncInit` or `keel::AsyncStart`).
  - `UndeclaredSubclass<C, T, Derived>` and `LeftOutOfAll<C, T, Derived>` →
    `UndeclaredProvider<C, T, Derived>`.
  - `RequiredConditional<C, T>` and `RequiredConditionalProvider<C, I, Provider>` →
    `RequiredConditional<C, T, Provider>` (Provider is T itself for a conditional component).
  - `examples/compile_errors.cpp` has 35 cases instead of 48, renumbered.
- Clang's first line of a compile-time diagnostic names the diagnostic with its types
  (`requirement 'fixed<keel::detail::MissingDependency<Server, Logger>>'`) instead of a
  per-diagnostic variable (`'dependencyComposed<Server, Logger>'`). Messages are unchanged.

### Fixed

- **Breaking:** `keel::After<I>` with several providers of `I` (not alternatives) is
  `AmbiguousDependency<C, I, TypeList<...>>`, as for `I` and `keel::Optional<I>`; it ordered
  after all of them silently. Write `keel::After<keel::All<I>>` for that. With
  `keel::Alternative<I>` providers only, it still comes after each; mixed with
  `keel::Provides<I>` providers it is `MixedProviders`. (#4)
- **Breaking:** a component that provides `I` and lists `I` in any form (`I`,
  `keel::Optional<I>`, `keel::After<I>`, `keel::All<I>`, `keel::Optional<keel::All<I>>`,
  `keel::After<keel::All<I>>`) depends on itself: `DependencyCycle<TypeList<C>>`, whatever
  the other providers of `I` (a second provider made `I`/`Optional<I>` `AmbiguousDependency`,
  and `After<I>` ordered after the others). `keel::After<C>` and `keel::After<keel::All<C>>`
  in `C` itself are cycles too; they did nothing. `All<I>` left the component itself out
  ("composite"); `getAll<I>()` now returns every enabled provider. A component that wants
  all the providers of `I`, or to come after the other providers of its own interface,
  provides another interface instead. (#5)
- A root `getComponent<I>()` of an alternative, or `start()`, called while `init()` is still
  running (from a component's hook) no longer reports a failed `init()`: the messages are
  `init() hasn't chosen among its alternatives yet (...)` and `start() called before init() returned`.
  `start()` called while `start()` runs reports `start() called while start() runs` instead
  of a failed `init()` or `start()`.

## 0.1.0 – 2026-11-09

First release: a single C++20 header, standard library only, no RTTI.

### Added

- Components with declared dependencies: `keel::Component<Deps...>`, `getComponent<T>()`
  checked against the declared list, and `keel::compose<...>()` to build an app from a
  list of components. The `keel::Component<...>` list holds only dependencies; what a
  component is (`keel::Provides<I>`, `keel::Alternative<I>`, `keel::Conditional`,
  `keel::AsyncInit`, `keel::AsyncStart`) goes in its other base classes. Listing one of
  them, or deriving from it privately or twice, is a compile error.
- Compile-time checks of the composition, one error per mistake, naming the types
  involved: missing, duplicate, abstract or non-component entries, dependency cycles,
  invalid dependency entries, accessor calls that don't match the declaration.
- Init order derived from the dependency graph (ties keep the list order); construction
  and destruction follow it.
- Optional dependencies: `keel::Optional<T>` and `findComponent<T>()`.
- Ordering-only dependencies: `keel::After<T>`.
- Lifecycle: `init()`, `start()`, `stop()` and `deinit()` in dependency order (reverse on
  the way down); a failed `init()` or `start()` rolls back and rethrows; `stop()` and
  `deinit()` are `noexcept`. `App::run`, `keel::run` and member-function entry points.
- Interfaces: `keel::Provides<I>`, with ambiguity reported at compile time and access to
  interfaces from the app. keel asks each component about the interfaces something refers
  to; a `Provides<I>` that nothing refers to is not checked. `ProvidesAsDependency`,
  `InaccessibleProvides`, `ProvidesAndAlternative`, and `Provides<const I>` (an error where
  the component is constructed) are compile errors.
- Collections: `keel::All<I>` and `keel::Optional<keel::All<I>>`, with `getAll<I>()`.
- Decisions at runtime: `keel::Conditional`, an opt-in base class whose `enabled()` lets
  configuration turn a component off (`InaccessibleConditional` if it isn't a public base,
  once), and `keel::Alternative<I>` (each component also a `keel::Conditional`) to choose
  one of several implementations. Like `Provides<I>`, an alternative is checked only for
  an I something refers to (`AlternativeAsDependency`, `InaccessibleAlternative`,
  `Alternative<const I>`), except that it must be a `keel::Conditional`
  (`AlternativeNotConditional<C>`, always checked). Nothing may require a conditional
  component except through `Alternative<I>`: `RequiredConditional`,
  `RequiredConditionalProvider`, `OnlyConditionalProviders` and `RunTargetConditional` are
  compile errors. So the only composition failures left to runtime are an
  `Alternative<I>` with none or several enabled.
  Code written against earlier development snapshots, where every component had a virtual
  `enabled()`: derive the components that override it from `keel::Conditional`. An old
  `bool enabled() const` without `override` and without `keel::Conditional` now compiles
  and is never asked; writing `override` catches it.
- Groups of components: `keel::Bundle<...>`; composition guards `keel::isValid` and
  `keel::requireValid`.
- Introspection: `initOrder()`, `timings()` and `toDot()` (Graphviz).
- Async startup: `keel::AsyncInit` and `keel::AsyncStart` run a component's `init()` or
  `start()` on a thread of its own, scheduled by dependencies (`AsyncAsDependency`,
  `InaccessibleAsync`); `App::setAsync(false)` runs everything on the calling thread.
- Successful lookups don't allocate.
- CMake: the `keel::keel` target (C++20, links `Threads::Threads`), install rules and a
  package config for `find_package(keel CONFIG)`.
- `keel.hpp` is generated from development headers in `include/keel/` by
  `tools/amalgamate.py`; CI checks that it is up to date. `#include <keel.hpp>` is unchanged.
- Tests (including compile-fail tests for each diagnostic), examples run as tests,
  documentation in `docs/`, and a GitHub Actions workflow.
