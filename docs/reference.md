# Reference

[keel](../README.md) › docs › Reference

Everything is in namespace `keel`, in `keel.hpp`. Names in `keel::detail` are internal; they
show up in compile errors, not in your code.

## API

### Declaring a component

| | |
|---|---|
| `keel::Component<Entries...>` | Base class. Each entry is one of the rows below: a dependency, and nothing else. |
| `T` | required dependency |
| `keel::Optional<T>` | optional dependency |
| `keel::After<T>` | ordering only |
| `keel::All<I>` | every provider of `I`, at least one |
| `keel::Optional<keel::All<I>>` | every provider of `I`, possibly none |
| `keel::After<keel::All<I>>` | ordering only, after every provider of `I`, possibly none |

`T`, `Optional<T>` and `After<T>` name one `T`: two providers are an error. A provider of
`I` can't list `I` in any form: that is a cycle, whatever the other providers.

What a component is goes in its other base classes:

| | |
|---|---|
| `public keel::Provides<I>` | implements the interface `I` (derive from `I` publicly too); one per interface. Checked only for an `I` something refers to |
| `public keel::AsyncInit` | its constructor on a thread of its own |
| `public keel::AsyncStart` | `start()` on a thread of its own |

The listed types may be incomplete in the component's header. Details:
[Dependencies and interfaces](dependencies.md), [Async startup](async.md).

Components that exist only in some configurations are options of a `keel::Choice<...>`
(see Composing below). Nothing may require them unless it is sure to have one: dependents
list `Optional<T>`, `After<T>`, `Optional<All<I>>` or `After<All<I>>`. Details:
[Decisions at runtime](runtime-decisions.md).

### Inside a component

| | |
|---|---|
| `T& getComponent<T>() const` | a required dependency (protected) |
| `T* findComponent<T>() const` | an optional dependency, or `nullptr` (protected) |
| `std::vector<I*> getAll<I>() const` | the providers of `I` that were built, in init order (protected) |
| `std::string_view componentName() const noexcept` | this component's name (public) |
| `virtual void start()` | lifecycle hook, may throw (default: nothing) |
| `virtual void stop() noexcept` | lifecycle hook, must not throw (default: nothing) |

The constructor initializes the component and the destructor releases it. The accessors
work from the constructor (member initializers included) to the destructor; in a component
an App didn't construct, they throw `keel::Error` and `componentName()` is empty. Details:
[Lifecycle](lifecycle.md).

### Composing

| | |
|---|---|
| `keel::compose<Cs...>(args...)` | returns a `keel::App<Cs...>`; `args` go to every component constructible from them |
| `keel::disableAsyncForDebugging` | first argument of `compose` or the `App` constructor: everything on the calling thread, in init order |
| `keel::App<Cs...>` | the composed application (`Cs` may include bundles); not copyable or movable |
| `keel::Bundle<Cs...>` | a named group of components |
| `keel::Boot<Cs...>` | listed in `App<...>`: components constructed before any choice; each is read by some `choose()` |
| `keel::Choice<Options...>` | base class of a decision, listed in `App<...>`: defines `static Pick choose(const T&...)` (each `T` a boot component) returning `pick<Option>()`; only the option picked is built |
| `keel::None` | the empty option of a choice |
| `keel::requireValid<Cs...>` | `true`, or the compile error `compose<Cs...>` would give |
| `keel::isValid<Cs...>` | `true` or `false`, never a compile error |
| `keel::run<AppType>(fn, args...)` | constructs `AppType(args...)`, calls `run(fn)`, destroys it, returns the result by value |

Details: [Composing an application](composition.md).

### On an `App`

| | |
|---|---|
| constructor `(args...)` | constructs every component in init order; with choices: `keel::Boot<...>`, the choices, then the rest. On a throw, destroys those constructed, in reverse |
| destructor | stops if started, then destroys every component in reverse order |
| `void start()` | `start()` in init order; once |
| `void stop() noexcept` | `stop()` in reverse order, if started |
| `decltype(auto) run(fn)` | start, `fn`, stop; returns `fn`'s result. `fn`: no arguments, the App, or `&C::f` |
| `T& getComponent<T>()` | a component, or the one provider of an interface (throws for an option not picked) |
| `static constexpr std::array<std::string_view, N> initOrder()` | component names in init order (every option's included) |
| `std::span<const keel::Timing> timings() const` | one entry per lifecycle step that ran (constructor, `start()`, `stop()`, destructor) |
| `std::string toDot() const` | the dependency graph in Graphviz DOT format |

Details: [Lifecycle](lifecycle.md), [Inspecting and testing](inspection-and-testing.md).

### Other

| | |
|---|---|
| `keel::Error` | composition and usage errors at runtime (derives from `std::logic_error`); see [Errors](errors.md) |
| `keel::Timing` | `{std::string_view component; keel::Phase phase; std::chrono::nanoseconds duration; bool failed;}` |
| `keel::Phase`, `keel::toString(Phase)` | `init` (the constructor), `start`, `stop`, `deinit` (the destructor) |
| `keel::typeName<T>()` | the name keel uses for `T`, as in `initOrder()` and `Timing::component` |

## Guarantees at a glance

- A component type exists **once** per application.
- A component can reach only what it **declared**, from its constructor to its destructor.
- What a component **requires** is always there: a missing provider, or one that exists
  only when some option is picked, doesn't compile. A choice picks exactly one option.
- **Construction and start** follow dependency order; **stop and destruction** follow the
  reverse.
- `start()` runs only after **every** component is constructed; destruction only after
  every component has stopped.
- A failed constructor or `start()` rolls back what was done, in reverse, and rethrows the
  exception unchanged. `stop()` and destructors can't throw.
- `getAll<I>()` lists the providers built, in init order; it is never empty for `All<I>`.
- Everything runs on the calling thread unless a component derives from `AsyncInit` or
  `AsyncStart`. Then components with no dependency path between them may run at the same
  time, and `stop()` and destruction still run on the calling thread.
- No RTTI. A type's identity is the address of a per-type variable; lookups go through a
  hash map. A lookup that succeeds doesn't allocate (`getAll<I>()` allocates only the vector
  it returns); error messages are built only when it throws. Still, components resolve their
  dependencies once, in the constructor, so there is no lookup on the hot path.

## Requirements and platform notes

- **C++20.** Exceptions are required (keel reports runtime errors by throwing); RTTI is not.
- **Compilers.** Developed with Apple clang 17 (macOS). CI builds with GCC 11 and 14,
  Clang 15 and 21 (Linux), Apple clang and MSVC; see the README's Requirements.
- **Threads.** The CMake target `keel::keel` links `Threads::Threads`. Copying the header
  without CMake, compile and link with `-pthread` on Linux.
- **MSVC and large compositions.** The init order is computed at compile time. MSVC's
  default constexpr step limit is about ten times lower than Clang's, so compositions of
  around a hundred components or more will likely need `/constexpr:steps1000000` there.
- **Names differ by compiler.** `keel::typeName<T>()`, `initOrder()`, `Timing::component`,
  `toDot()` and error messages use the type name as the compiler spells it: anonymous
  namespaces, template arguments and spacing vary between Clang, GCC and MSVC.
- **MSVC compile errors.** Most of keel's errors show the real types on MSVC too
  (`MissingDependency<Server, Logger>`). A few, around bundles and `run(&C::f)` targets,
  may still show a type as an internal name, so
  keel's own compile-fail tests accept the diagnostic's name alone there.
- **CMake.** Use `add_subdirectory` or `FetchContent`, or install keel and use
  `find_package(keel CONFIG)`; either way, link `keel::keel`. The installed package accepts
  the same minor version only (before 1.0, a new minor version may change the API).
  `KEEL_INSTALL` is off when keel is a subdirectory, so a parent project that
  `install(EXPORT)`s a target linking `keel::keel` must set `KEEL_INSTALL=ON`, or CMake
  reports that keel is "not in any export set".

## Limitations

- **The set of components is fixed at compile time.** Configuration can pick among options
  (`keel::Choice<...>`), and `main()` can choose between compositions. Components known only at runtime, such as plugins loaded
  from a configuration file, are not supported.
- **Constructor arguments go to every component that accepts them.** A near miss (an
  ambiguous constructor, one that takes only some of the arguments, a move-only argument)
  silently falls back to the default constructor. Give components distinctive parameter
  types, such as a settings struct.
- **One start per App.** After `stop()` there is no `start()` again; create a new App.
- **Complete types for the checks.** `isValid`, `requireValid` and `compose` need every
  component defined where they first see it. A guard on a forward-declared component makes
  it "not a component" for the rest of the translation unit.
- **One error per use site.** A mistake is reported once per place that runs into it (two
  components depending on an ambiguous interface: two errors).
- **Async threads** are one per async component and phase, created when the phase begins.
  Names, stack sizes and affinity are not configurable.
- **Shared libraries.** A type's identity is the address of a per-type variable. Keep keel's
  symbols visible (default visibility) when an App spans shared libraries, or a type may
  get two identities.
- **Interfaces nothing refers to are invisible.** keel can't list a class's base classes,
  so it checks a `keel::Provides<I>` only for an `I` that some entry, `getComponent<I>()` or
  `run(&I::f)` refers to. Otherwise it isn't checked (`NotDerivedFromInterface`,
  `InaccessibleBase`) and `toDot()`
  doesn't show it.
- `getAll<I>()` returns a new vector per call (call it in the constructor), and the composition
  root has no `getAll`.
