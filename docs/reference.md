# Reference

[keel](../README.md) › docs › Reference

Everything is in namespace `keel`, in `keel.hpp`. Public names are lowercase. Names in
`keel::detail` are internal; they show up in compile errors (the diagnostics keep
CamelCase names, such as `MissingDependency`), not in your code.

## API

### Declaring a component

A component is a class. It declares any of these nested aliases; all are optional.

| Alias | Kind | Meaning |
|---|---|---|
| `using dependencies = keel::uses<E...>;` | `keel::uses` | what it uses; the constructor is `explicit C(dependencies d)` |
| `using ordering = keel::after<E...>;` | `keel::after` | what it comes after, without access |
| `using provides = keel::implements<I...>;` | `keel::implements` | the interfaces it can be found by; it derives from each publicly |
| `using lifecycle = keel::stages<S...>;` | `keel::stages` | the stages it takes part in |

Each alias names the kind itself, not a class derived from it (`WrongDeclaration`). A
class without `dependencies` is default-constructed. Nested aliases are inherited by
subclasses. Details: [Dependencies and interfaces](dependencies.md),
[Lifecycle](lifecycle.md).

| Entry | In | Meaning | Read with |
|---|---|---|---|
| `T` | `uses` | required | `d.get<T>()`: `T&` |
| `keel::optional<T>` | `uses` | optional | `d.find<T>()`: `T*`, `nullptr` if not built |
| `keel::all<I>` | `uses` | every provider of `I`, at least one | `d.all<I>()`: `std::span<I* const>` |
| `keel::optional<keel::all<I>>` | `uses` | every provider of `I`, possibly none | `d.all<I>()` |
| `T` | `after` | ordering only, after `T` if it is built | |
| `keel::all<I>` | `after` | ordering only, after every provider of `I`, possibly none | |

`T`, `optional<T>` and `after<T>` name one `T`: two providers are an error. A provider of
`I` can't list `I` in any form: that is a cycle, whatever the other providers. Types in
`uses` and `after` may be incomplete in the component's header.

#### `keel::uses<E...>`

```cpp
template <class... Entries>
class uses {
public:
    uses(Handed<Entries>... entries) noexcept;  // T& for T, T* for optional<T>, std::span<I* const> for all<I>
    template <class T> T& get() const noexcept;                   // T declared required
    template <class T> T* find() const noexcept;                  // T declared optional<T>
    template <class I> std::span<I* const> all() const noexcept;  // all<I> or optional<all<I>>
};
```

- Each accessor `static_assert`s that the entry is declared that way; the message names the
  right accessor.
- The constructor takes one value per entry, in order, so a test writes
  `C c({fakeA, nullptr, {}});`.
- `keel::after<...>` as an entry is the compile error `OrderingInUses<C, keel::after<...>>`,
  reported where `C` is composed.
- What it hands out stays valid for the component's life: references and pointers to
  components that outlive it, spans over arrays keel owns.

#### Traits, for classes you can't change

```cpp
template <class C> struct dependencies : uses<> {};     // specialize: : keel::uses<...>
template <class C> struct ordering : after<> {};        // specialize: : keel::after<...>
template <class C> struct provides : implements<> {};   // specialize: : keel::implements<...>
template <class C> struct lifecycle : stages<> {};      // specialize: : keel::stages<...>
```

A nested alias wins over the trait. A class whose `dependencies<C>` is specialized (and has
no nested `dependencies`) is constructed with plain parameters, one per entry, in order
(`T&`, `T*`, `std::span<I* const>`): a looser check. Details:
[Classes you can't change](dependencies.md#classes-you-cant-change).

#### `keel::component<C>`

```cpp
template <class C>
concept component = /* ... */;
```

True for a class keel can construct on its own terms: a complete, non-abstract class,
declarations of the right kinds, public derivation from each interface in its `provides`,
a constructor matching them, a `noexcept` destructor.
Whether its dependencies exist is the composition's check.

### Stages

| | |
|---|---|
| `keel::stages<S...>` | a component's stages (its `lifecycle`), or the app's stages in the order they come up |
| `keel::start_stop` | `name` `"start_stop"`; `up(c)` calls `c.start()`, `down(c)` calls `c.stop()`, which must be `noexcept` |

A stage is a type with `static constexpr std::string_view name`, `static void up(C&)` and
`static void down(C&) noexcept`, usually constrained with `requires` (see
[Writing a stage](lifecycle.md#writing-a-stage)). An app lists each stage once
(`DuplicateStage`), only stages (`NotAStage`), and at most 64 (`TooManyStages`).

### Composing

| | |
|---|---|
| `keel::composition<Entries...>` | the parts of an application: components, bundles, `boot<...>`, choices, `external<T>` (top level, or in a bundle listed there) |
| `static constexpr auto result()` | on a composition: the graph as a `keel::graph<N, E>`, computed at compile time |
| `keel::bundle<Cs...>` | a named group of components (and choices, and at the top level externals), expanded in place |
| `keel::boot<Cs...>` | components constructed before any choice is made; each is read by some `choose()` |
| `keel::external<T>` | an object owned by the caller, passed to the app's constructor by reference |
| `keel::choice<Options...>` | base class of a decision; see below |
| `keel::none` | the empty option of a choice |
| `keel::is_valid<Composition, Lifecycle = stages<start_stop>>` | `constexpr bool`: whether the app would pass the compile-time checks; never a compile error |
| `keel::require_valid<Composition, Lifecycle = stages<start_stop>>` | `true`, or the compile error the app would give |

#### `keel::choice<Options...>`

```cpp
template <class... Options>
struct choice {
    class selection {  // which option choose() picked
    public:
        constexpr std::size_t index() const noexcept;
    };
    template <class Option>
    static constexpr selection select() noexcept;  // Option exactly as listed
};

struct StorageChoice : keel::choice<DiskStorage, keel::bundle<DbStorage, Database>, keel::none> {
    static selection choose(const Config& config);  // each parameter a boot component or an external
};
```

Each option is a component, a `keel::bundle<...>` or `keel::none`; a choice has 1 to 64
options (`EmptyChoice`, `TooManyOptions`). Each parameter of `choose()` is a `const`
reference. A choice is listed in the composition, or in a bundle listed there, and derives
from `keel::choice<...>` publicly; choices don't nest and aren't boot components
(`MisplacedChoice`). Only the option picked is built. Details:
[Decisions at runtime](runtime-decisions.md).

### Execution policies

| | |
|---|---|
| `keel::sequential` | everything on the calling thread (default) |
| `keel::own_thread<Cs...>` | each listed component's constructor, stages and destructor on a thread of its own, kept until it is destroyed; the others on the calling thread |
| `keel::parallel` | constructors and `up` of independent components at the same time; `down` and destructors in reverse order on the calling thread |
| `keel::disable_async_for_debugging` | a constant of type `keel::disable_async`: first argument of the app's constructor (or after `fn` in `keel::run`): everything on the calling thread, in construction order |

Details: [Execution policies](execution-policies.md).

### `keel::app<Composition, Lifecycle, Policy>`

```cpp
template <class Composition, class Lifecycle = stages<start_stop>, class Policy = sequential>
class app {
public:
    template <class... Xs> explicit app(Xs&... externals);
    template <class... Xs> explicit app(disable_async, Xs&... externals);
    app(const app&) = delete;  // not copyable or movable
    ~app();

    template <class Fn> decltype(auto) run(Fn&& fn);
    template <class T> T& get();
    template <class T> T* find();

    static constexpr std::array<std::string_view, N> init_order() noexcept;
    std::span<const timing> timings() const noexcept;
    std::string to_dot() const;
};
```

| | |
|---|---|
| constructor | takes exactly the composition's externals, in order, by non-const reference (else `ExternalsMismatch`). Constructs every component in dependency order; with choices: `boot<...>`, then each `choose()`, then the rest. On a throw, destroys those constructed, in reverse, and rethrows |
| destructor | brings down every stage that is up, in reverse, then destroys every component in reverse order |
| `run(fn)` | every stage up in order, `fn`, every stage down in reverse; returns `fn`'s result. `fn` is `fn()`, `fn(app&)`, or `&C::f` on a component or interface `C`. Once per app (`keel::error` otherwise). On a throw anywhere, whatever is up comes down and the exception propagates |
| `get<T>()` | a component, an external, or the one provider of an interface; `keel::error` if its option wasn't picked |
| `find<T>()` | the same, or `nullptr` if it isn't built |
| `init_order()` | names in construction order, externals and every option included |
| `timings()` | one `keel::timing` per step that ran, in the order they finished; a later `keel::testing` step may invalidate an earlier span |
| `to_dot()` | the dependency graph in Graphviz DOT format |

| | |
|---|---|
| `keel::run<AppType>(fn, externals...)` | constructs `AppType(externals...)`, calls `run(fn)`, destroys it, returns the result by value |
| `keel::testing::up<S>(app)` | brings stage `S` up; `S` must be the app's next stage, and `run()` not called yet (`keel::error` otherwise). Strong guarantee: if it throws, the components that finished `S` are brought down for it first |
| `keel::testing::down<S>(app)` | brings stage `S` down; `S` must be the last stage up (`keel::error` otherwise) |

Details: [Composing an application](composition.md), [Lifecycle](lifecycle.md),
[Inspecting and testing](inspection-and-testing.md).

### Introspection

```cpp
enum class step { construct, up, down, destroy };
constexpr std::string_view to_string(step s) noexcept;  // "construct", "up", "down", "destroy"

struct timing {
    std::string_view component;           // as in app::init_order()
    keel::step step;
    std::string_view stage;               // the stage's name for up and down, else empty
    std::chrono::nanoseconds duration;    // std::chrono::steady_clock
    bool failed;                          // the call threw
};

enum class edge_kind { required, optional, after, all, optional_all, after_all };
struct node {
    std::string_view name;
    bool boot;                    // in keel::boot<...>
    bool external;                // a keel::external<T>
    std::string_view option_of;   // the choice it is an option of, else empty
};
struct edge {
    std::size_t from;             // nodes[from] uses (or comes after) nodes[to]
    std::size_t to;
    edge_kind kind;
};
template <std::size_t N, std::size_t E>
struct graph {
    std::array<node, N> nodes;    // in construction order
    std::array<edge, E> edges;
};

template <class T>
constexpr std::string_view type_name() noexcept;  // as in init_order() and timing::component
```

### Errors

| | |
|---|---|
| `keel::error` | usage errors at runtime; derives from `std::logic_error`; see [Errors](errors.md#at-runtime-keelerror) |

### Utility: `keel::named<T, "name">`

```cpp
template <std::size_t N>
struct fixed_string;  // a string usable as a template argument

template <class T, fixed_string Name>
class named : public T {
public:
    static constexpr std::string_view instance = Name.view();
    using dependencies = /* T::dependencies, or keel::uses<> if T declares none */;
    explicit named(dependencies d);  // calls T(d, instance)
};
```

A distinct component type per instance of `T`, for several instances of one class. `T` has
a constructor `T(dependencies d, std::string_view instance)`; without it, the error is
`ConstructorMismatch<keel::named<T, ...>, ...>`. Built on the public declarations only. Details:
[Patterns](patterns.md#several-instances-of-the-same-class).

## Guarantees at a glance

- A component type exists **once** per application.
- A component gets only what it **declared**, through its constructor; what it gets is
  valid until it is destroyed.
- What a component **requires** is always there: a missing provider, or one that exists
  only when some option is picked, doesn't compile. A choice picks exactly one option.
- **Construction** follows dependency order; **destruction** the reverse.
- **Stages** come up in the app's order, after every component is constructed, and go down
  in reverse, before any is destroyed. Within a stage, a component comes up after its
  dependencies (transitively) and goes down before them.
- A failed constructor rolls back what was constructed, in reverse, and rethrows the
  exception unchanged. A failed `up` brings that stage down for the components that
  finished it (strong guarantee per stage), then the earlier stages, and rethrows
  unchanged. Stage `down`s and destructors can't throw.
- `run` runs once per app.
- `d.all<I>()` lists the providers built, in construction order; it is never empty for
  `all<I>`.
- Every execution policy keeps the order. `sequential` runs everything on the calling
  thread; `own_thread<C>` keeps C's whole life on one thread; `parallel` runs constructors
  and `up`s concurrently and `down`s and destructors on the calling thread. The thread
  safety of the components' own code is the user's.
- No RTTI. After construction there are no lookups: components keep what their
  constructor received.

## Requirements and platform notes

- **C++20, with exceptions.** keel reports runtime errors and rolls back by throwing;
  `-fno-exceptions` is not supported. RTTI is not needed.
- **Compilers.** Developed with Apple clang 17 (macOS). CI builds with GCC 11 and 14,
  Clang 15 and 21 (Linux), Apple clang and MSVC; see the README's Requirements.
- **Threads.** The CMake target `keel::keel` links `Threads::Threads`. Copying the header
  without CMake, compile and link with `-pthread` on Linux.
- **Large compositions.** The construction order is computed at compile time. With the default
  limits of GCC and of Clang 17 or newer, an app of 300 components compiles and runs, including
  `Composition::result()`, `to_dot()` and a `keel::all<I>` of 300 providers. Older Clang needs
  `-fconstexpr-steps=10000000` at that size. MSVC's default constexpr step limit is about ten
  times lower: compositions of around a hundred components or more need
  `/constexpr:steps10000000` (keel's tests set both).
- **GCC 11 and one-entry dependencies.** GCC 11 finds `C c({x});` ambiguous when
  `keel::uses<...>` has a single entry; write `C c(C::dependencies{x});`.
- **Names differ by compiler.** `keel::type_name<T>()`, `init_order()`,
  `timing::component`, `node::name`, `to_dot()` and error messages use the type name as the
  compiler spells it: anonymous namespaces, template arguments and spacing vary between
  Clang, GCC and MSVC.
- **MSVC compile errors.** Most of keel's errors show the real types on MSVC too
  (`MissingDependency<Server, Logger>`). A few, around bundles and `run(&C::f)` targets,
  may still show a type as an internal name, so keel's own compile-fail tests accept the
  diagnostic's name alone there.
- **CMake.** Use `add_subdirectory` or `FetchContent`, or install keel and use
  `find_package(keel CONFIG)`; either way, link `keel::keel`. The installed package accepts
  the same minor version only (before 1.0, a new minor version may change the API).
  `KEEL_INSTALL` is off when keel is a subdirectory, so a parent project that
  `install(EXPORT)`s a target linking `keel::keel` must set `KEEL_INSTALL=ON`, or CMake
  reports that keel is "not in any export set".

## Limitations

- **The set of components is fixed at compile time.** Configuration can pick among options
  (`keel::choice<...>`), and `main()` can choose between compositions. Components known only
  at runtime, such as plugins loaded from a configuration file, are not supported.
- **One instance per type.** Several instances of one class need a type each
  (`keel::named<T, "name">`, or a template with a tag).
- **One boot stage, no nested choices, no re-choosing while running.** A choice is made
  once, in the app's constructor. A choice inside an option is `MisplacedChoice`.
- **One run per app.** After `run` returns there is no second run; create a new app.
- **Classes declared from outside get a looser check.** Their plain constructor parameters
  are checked with `std::is_constructible`, which accepts a by-value parameter (a silent
  copy). Extra defaulted constructor parameters are accepted for any class.
- **Complete types for the checks.** `is_valid`, `require_valid` and the app need every
  component defined where they first see it. A guard on a forward-declared component makes
  it "not a component" for the rest of the translation unit.
- **One error per use site.** A mistake is reported once per place that runs into it (two
  components depending on an ambiguous interface: two errors).
- **Threads** are created per `own_thread` component, and per phase for `parallel`'s
  helpers. Names, stack sizes and affinity are not configurable. `parallel` and
  `own_thread` can't be combined in one app.
