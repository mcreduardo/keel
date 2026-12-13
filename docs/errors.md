# Errors

[keel](../README.md) › docs › Errors

## At compile time

Each mistake produces **one** error. The diagnostic is a class template named after the
mistake, in `keel::detail`, and its template arguments name the types involved. With Clang,
the first line already says it:

```
error: static assertion failed due to requirement 'fixed<keel::detail::MissingDependency<Server, Logger>>':
keel: missing dependency: the Component in MissingDependency<Component, Dependency> needs Dependency, and
no component of the composition is or provides it.
```

and the notes below it end with the line of your code that used the app type. Read the
message as a sentence with the template parameters filled in: `Server` needs `Logger`.

"One error" is per mistake *and* per place that runs into it: two components that both
depend on an ambiguous interface give two errors, like an undeclared variable used twice. A
mistake in a component's own declarations (a duplicate, an invalid entry) suppresses the
errors that would follow from it, so the declaration is the one error.

[`examples/compile_errors.cpp`](../examples/compile_errors.cpp) triggers each diagnostic
below: build it with `-DKEEL_ERROR=N`, the number in parentheses after each heading (the
table at the top of the file lists them).

In the examples, `App<...>` stands for `keel::app<keel::composition<...>>`, and the
classes are complete unless said otherwise.

### The composition's list

**`NotAComponent<T>`** (1). `T` is in the composition but isn't a class keel can construct: not
a class, not defined at that point, or one of keel's own markers in the wrong place
(`keel::external<T>` belongs in the composition's top-level list, or a bundle listed there;
not in `keel::boot<...>` or a choice's option).

```cpp
struct Settings;  // declared, not defined
using A = App<Settings, Config>;  // NotAComponent<Settings>
```

Fix: include the definition, move the marker, or remove it. A `keel::bundle<...>` is
expanded only when listed as is, not through a class derived from it.

**`DuplicateComponent<T>`** (2). `T` is listed more than once, counting the components of
bundles.

```cpp
using Core = keel::bundle<Config, Logger>;
using Diagnostics = keel::bundle<Logger>;
using A = App<Core, Diagnostics>;  // DuplicateComponent<Logger>
```

Fix: list it once. For overlapping groups, make the shared part its own bundle. For two
instances of one class, give each its own type
([Patterns](patterns.md#several-instances-of-the-same-class)). A choice listed twice is
`DuplicateComponent<Choice>` too.

**`AbstractComponent<T>`** (3). `T` has a pure virtual function, so it can't be created.

Fix: compose the concrete class. If others depend on `T`, let `T` provide itself
(`using provides = keel::implements<T>;`) so a subclass is found as `T`.

**`EmptyComposition<>`** (4). The composition has no component: `keel::composition<>`, only
empty bundles, or only externals. Fix: list a component.

**`DuplicateBundle<B>`** (5). The bundle `B` is reached twice: listed twice, or also inside
another bundle.

```cpp
using Core = keel::bundle<Config, Logger>;
using Service = keel::bundle<Core, DiskStorage>;
using A = App<Core, Service>;  // DuplicateBundle<keel::bundle<Config, Logger>>
```

Fix: list it once.

### A component's declarations

**`WrongDeclaration<C, Expected>`** (11). One of `C`'s nested aliases has the wrong kind:
`dependencies` must be a `keel::uses<...>`, `ordering` a `keel::after<...>`, `provides` a
`keel::implements<...>`, `lifecycle` a `keel::stages<...>`. `Expected` is the kind it
needs, shown empty (`keel::uses<>`, `keel::after<>`, ...). The alias names the kind itself,
not a class derived from it. A specialization of a trait (`keel::dependencies<C>`,
`keel::ordering<C>`, `keel::provides<C>`, `keel::lifecycle<C>`) is the other way round: it
derives from the matching kind.

```cpp
struct Server {
    using provides = keel::uses<Config>;  // WrongDeclaration<Server, keel::implements<>>
};
```

Fix: use the kind the alias takes. What a class uses goes in `dependencies`, what it is in
`provides`. For a class derived from a kind (`struct MyUses : keel::uses<Config> {}`), name
the kind instead: `using dependencies = keel::uses<Config>;`.

**`PrivateDeclaration<C>`** (45). `C` declares `dependencies`, `ordering`, `provides` or
`lifecycle` where keel can't read it: private or protected, the default in a `class`.

```cpp
class Server {
    using dependencies = keel::uses<Config>;  // private: PrivateDeclaration<Server>
public:
    explicit Server(dependencies d);
};
```

Fix: declare them under `public:`. (keel can't see this in a `final` class; there it reads
as no declaration.)

**`ConstructorMismatch<C, Dependencies>`** (39). keel can't construct `C` the way it constructs
components:

- a class with `using dependencies = keel::uses<...>` needs a public constructor that takes
  it, `explicit C(dependencies d)`;
- a class whose dependencies are declared from outside (`keel::dependencies<C>`
  specialized) needs a public constructor that takes each entry in order (`T&`, `T*` for
  `keel::optional<T>`, `std::span<I* const>` for `keel::all<I>`);
- any other class needs a public default constructor.

```cpp
struct Server {
    using dependencies = keel::uses<Config>;
    explicit Server(Config&);  // ConstructorMismatch<Server, keel::uses<Config>>
};
```

Fix: take `dependencies`, and read the dependencies from it. For a class with no
declarations, `Dependencies` is `keel::dependencies<C>`: add a default constructor, or
declare what the constructor needs.

`keel::named<T, "name">` needs `T(dependencies d, std::string_view instance)` (with
`keel::uses<>` as `dependencies` if `T` declares none). Without it, the error is
`ConstructorMismatch<keel::named<T, ...>, ...>`. Fix: add that constructor to `T`.

**`ThrowingDestructor<C>`** (42). `C`'s destructor may throw (`noexcept(false)`, or a member's
destructor that may). keel destroys components during unwinding, so a destructor must not
throw. Fix: handle the failure inside; remove `noexcept(false)`.

**`DuplicateDependency<C>`** (9). `C` lists a dependency twice across its `keel::uses<...>` and
`keel::after<...>`. `T`, `keel::optional<T>`, `keel::all<T>` and
`keel::optional<keel::all<T>>`, and `T` or `keel::all<T>` in `keel::after<...>`, all name
`T`.

```cpp
struct Server {
    using dependencies = keel::uses<Logger>;
    using ordering = keel::after<Logger>;  // DuplicateDependency<Server>
    explicit Server(dependencies);
};
```

Fix: keep the one entry that says what you mean. A dependency already orders: `after<T>`
next to `T` adds nothing.

**`InvalidDependency<C, Entry>`** (8). An entry of `C`'s `keel::uses<...>` or `keel::after<...>`
isn't a dependency:

- a `keel::bundle<...>`. Fix: list the components it uses, each on its own; a bundle only
  groups components for a composition.
- `keel::all<keel::optional<I>>`. Fix: write `keel::optional<keel::all<I>>` for a list that
  may be empty.
- another keel declaration (`keel::implements<...>`, `keel::stages<...>`, ...). Fix: give it
  its own alias.
- a `keel::choice<...>`. A choice is never constructed. Fix: depend on what its options
  provide (`Storage`, not `StorageChoice`).
- a type no dependency can name: `T` in `T`, `keel::optional<T>` and `keel::all<T>` must be
  a class type, not a reference, not `const` or `volatile`. Fix: name the plain class, e.g.
  `keel::optional<Metrics>`. The constructor decides what it keeps as `const`.

```cpp
struct Server {
    using dependencies = keel::uses<keel::optional<const Metrics>>;  // InvalidDependency<Server, keel::optional<const Metrics>>
    explicit Server(dependencies);
};
```

**`OrderingInUses<C, keel::after<T>>`** (17). `C` lists `keel::after<...>` inside its
`keel::uses<...>`. It is reported where `C` is composed (or checked with `is_valid`,
`require_valid` or `keel::component<C>`); a class that is never composed gets no error. Fix:
move it to `using ordering = keel::after<...>;`.

### Dependencies

**`MissingDependency<C, T>`** (6). `C` requires `T`, and no component of the composition is or
provides `T`.

```cpp
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies);
};
using A = App<Server, Config>;  // MissingDependency<Server, Logger>
```

Fix: compose `T` (or a provider of it), or make the dependency `keel::optional<T>`.

**`DependencyCycle<TypeList<...>>`** (7). The listed components depend on each other in a
cycle. Only the components *on* a cycle are named, not those that merely depend on it.

```cpp
struct Q;
struct R;
struct P { using dependencies = keel::uses<Q>; explicit P(dependencies); };
struct Q { using dependencies = keel::uses<R>; explicit Q(dependencies); };
struct R { using ordering = keel::after<P>; };
struct Outside { using dependencies = keel::uses<P>; explicit Outside(dependencies); };
using A = App<Outside, P, Q, R>;  // DependencyCycle<TypeList<P, Q, R>>
```

Fix: break the cycle. Usually one direction is a call that should be a callback or an
interface owned by the lower component, or two components that should be one. Every kind of
entry orders (required, `optional`, `all`, `after`), so each can close a cycle.

A component that provides `I` and lists `I` in any form (`I`, `optional<I>`, `all<I>`,
`optional<all<I>>`, `after<I>`, `after<all<I>>`) depends on itself:
`DependencyCycle<TypeList<C>>`, whatever the other providers of `I` (with a second provider
it is a cycle, not `AmbiguousDependency`). Its subclasses inherit both. So does `after<C>`
in `C` itself. An aggregator of `I` provides another interface instead (see
[Collections](dependencies.md#collections-keelalli-and-keeloptionalkeelalli)):

```cpp
struct AllChecks : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit AllChecks(dependencies);
};
using A = App<AllChecks, Database>;  // DependencyCycle<TypeList<AllChecks>>
```

**`AmbiguousDependency<C, I, TypeList<Providers...>>`** (12). `C` needs one `I` (it lists `I`,
`optional<I>` or `after<I>`), and several components that are or provide it can exist at
the same time: several in the main list, or one there and one in an option. (If `C` is one
of them, it is a `DependencyCycle` instead.) Providers in different options of one choice
are fine: only one is built.

```cpp
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies);
};
using A = App<Service, DiskStorage, MemoryStorage>;
// AmbiguousDependency<Service, Storage, TypeList<DiskStorage, MemoryStorage>>
```

Fix, depending on what you mean: compose only one; depend on the one you want by its own
type (or a [role interface](patterns.md#picking-one-of-several-providers-role-interfaces));
use every provider with `keel::all<I>` (come after every provider with
`keel::after<keel::all<I>>`); or let configuration choose: make them options of one
`keel::choice<...>` (or create the configured one in a single component: see
[Decisions at runtime](runtime-decisions.md)).

**`UndeclaredProvider<C, T, Derived>`** (13). `C` depends on `T` (as `T`, `optional<T>`,
`all<T>`, in `after<...>`, ...), and `Derived` derives from `T` without providing it. keel
matches exact types, so `Derived` would never be found: a missing dependency, or a
component silently left out of `all<T>`.

```cpp
struct PrometheusMetrics : Metrics {};
struct Server {
    using dependencies = keel::uses<Metrics>;
    explicit Server(dependencies);
};
using A = App<Server, PrometheusMetrics>;  // UndeclaredProvider<Server, Metrics, PrometheusMetrics>
```

Fix: declare it in `Derived`, `using provides = keel::implements<T>;`. If `T` is itself a
component, compose `T`, or let `T` provide itself so that its subclasses inherit it; or
depend on `Derived`.

**`MissingProvider<C, I>`** (14). `C` uses `keel::all<I>`, which needs at least one provider, and
no component of the composition is or provides `I`.

Fix: compose a provider, or use `keel::optional<keel::all<I>>` if none is fine.

**`NotDerivedFromInterface<C, I>`** (10). `C` lists `I` in its `keel::implements<...>` but
doesn't derive from `I` publicly and unambiguously, or `I` isn't defined at that point.

```cpp
struct Archive {
    using provides = keel::implements<Storage>;  // forgot ": public Storage"
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies);
};
using A = App<Service, Archive>;  // NotDerivedFromInterface<Archive, Storage>
```

Fix: derive publicly from `I` (`struct` bases are public by default, `class` bases
private). keel checks every composed component, whether or not anything refers to `I`
(`keel::component<C>` checks it too). The dependencies on `I` aren't also reported as
missing or ambiguous: that follows from the mistake.

### Inside a constructor

The accessors of `keel::uses<...>` check what was declared. These fire where the
constructor is compiled, composed or not. The message says which accessor to use instead.
`examples/compile_errors.cpp` has four of them: 15 (`get<T>()` on an undeclared `T`), 16
(`get<T>()` on `optional<T>`), 18 (`find<T>()` on a required `T`) and 19 (`all<I>()` on a
required `I`).

| Mistake | Message | Fix |
|---|---|---|
| `d.get<T>()` for a `T` the list doesn't name | `get<T>() requires T in this class's keel::uses<...>` | list `T` |
| `d.get<T>()` on `optional<T>` | `T is declared keel::optional<T>; use find<T>(), which may return nullptr` | `d.find<T>()` |
| `d.get<T>()` or `d.find<T>()` on `all<T>` or `optional<all<T>>` | `T is declared keel::all<T> (or keel::optional<keel::all<T>>); use all<T>()` | `d.all<T>()` |
| `d.find<T>()` on a required `T` | `T is a required dependency; use get<T>(), which never returns nullptr` | `d.get<T>()` |
| `d.find<T>()` for a `T` the list doesn't name | `find<T>() requires keel::optional<T> in this class's keel::uses<...>` | list `optional<T>` |
| `d.all<I>()` on a required `I` | `I is a required dependency (one provider); use get<I>(), or declare keel::all<I>` | `d.get<I>()`, or list `all<I>` |
| `d.all<I>()` on `optional<I>` | `I is declared keel::optional<I> (at most one provider); use find<I>(), or declare keel::optional<keel::all<I>>` | `d.find<I>()`, or list `optional<all<I>>` |
| `d.all<I>()` for an `I` the list doesn't name | `all<I>() requires keel::all<I> or keel::optional<keel::all<I>> in this class's keel::uses<...>` | list one of them |

Each message starts with `keel:`. A type that is only in `keel::after<...>` isn't in `d`
at all: to use it, move it to `keel::uses<...>`.

### Stages

**`StageNotInApp<S, TypeList<Components...>>`** (40). The listed components take part in the
stage `S` (their `lifecycle`), and the app's lifecycle (its second template argument,
`keel::stages<keel::start_stop>` by default) doesn't have `S`. One error per stage, naming
every component that lists it.

```cpp
struct Arm {
    using lifecycle = keel::stages<Home>;
    void home();
    void park() noexcept;
};
using A = App<Arm>;  // StageNotInApp<Home, TypeList<Arm>>: the app has only start_stop
```

Fix: add `S` to the app's `keel::stages<...>`
(`keel::app<keel::composition<Arm>, keel::stages<Home>>`), or remove it from the
components' lifecycles. The same applies to `keel::is_valid` and `keel::require_valid`,
whose lifecycle defaults to `keel::stages<keel::start_stop>`.

**`CannotDoStage<C, S>`** (20). `C` takes part in `S`, and `S::up(c)` or `S::down(c)` doesn't
compile for it, or `S::down(c)` isn't `noexcept`.

```cpp
struct Server {
    using lifecycle = keel::stages<keel::start_stop>;
    void start();
    void stop();  // CannotDoStage<Server, keel::start_stop>: stop() must be noexcept
};
```

Fix: give `C` what the stage calls (`keel::start_stop` needs `void start()` and
`void stop() noexcept`), or remove the stage from its lifecycle. For a stage of your own,
declare its `down` `noexcept`. A stage written with `requires` clauses (see
[Lifecycle](lifecycle.md#writing-a-stage)) gets this error instead of one inside its `up`.

**`UndeclaredLifecycle<C, S>`** (41). `C` is written for keel (it declares `dependencies`,
`ordering` or `provides`) and could do `S`, one of the app's stages (it has `start()` and
`stop()`, say), but declares no `lifecycle`, so keel would never call them.

```cpp
struct Server {
    using dependencies = keel::uses<Config>;
    explicit Server(dependencies);
    void start();
    void stop() noexcept;  // UndeclaredLifecycle<Server, keel::start_stop>
};
```

Fix: `using lifecycle = keel::stages<S>;`, or `using lifecycle = keel::stages<>;` if the
functions aren't for keel.

**`DuplicateStage<S>`** (47). The app's `keel::stages<...>` lists `S` more than once.

```cpp
using A = keel::app<keel::composition<Server>, keel::stages<keel::start_stop, keel::start_stop>>;
// DuplicateStage<keel::start_stop>
```

Fix: list each stage once.

**`NotAStage<S>`** (48). A type in the app's `keel::stages<...>` isn't a stage: it has no
`static constexpr std::string_view name`.

```cpp
using A = keel::app<keel::composition<Logger>, keel::stages<keel::start_stop, Logger>>;  // NotAStage<Logger>
```

Fix: list stages only; a stage has a `name`, a static `up(c)` and a static `noexcept`
`down(c)` ([Writing a stage](lifecycle.md#writing-a-stage)).

**`TooManyStages<>`**. The app lists more than 64 stages. Fix: use fewer stages.

`keel::is_valid` and `keel::require_valid` check the stages of the lifecycle they are given.

### The app's template arguments and constructor

**`OwnThreadNotComposed<C>`** (43). `keel::own_thread<...>` lists `C`, which isn't a component
of the composition (an option of a choice counts). Fix: remove it from the policy, or
compose it. `is_valid` and `require_valid` don't see the policy; the app does.

**An unknown policy.** The app's third template argument isn't `keel::sequential`,
`keel::own_thread<...>` or `keel::parallel`: a `static_assert`, `keel: the third template
argument of keel::app is an execution policy: ...`.

**Not a composition.** `keel::app<A, B>` where `A` isn't a `keel::composition<...>` or `B`
isn't a `keel::stages<...>`: a `static_assert`,
`keel::app<Composition, Lifecycle, Policy>: Composition is a keel::composition<...>,
Lifecycle a keel::stages<...>`.

**`ExternalsMismatch<TypeList<Expected...>, TypeList<Given...>>`** (44). The app's
constructor was given other objects than the composition's `keel::external<T>` list.
`Expected` is what the composition lists, in order; `Given` is what was passed. The
constructor takes exactly those, in that order, as non-const lvalues (after
`keel::disable_async_for_debugging`, if given), and nothing else. The same holds for the
arguments of `keel::run<AppType>(fn, ...)` after `fn`.

```cpp
using A = keel::app<keel::composition<keel::external<CliArgs>, Logger>>;
A app;  // ExternalsMismatch<TypeList<CliArgs>, TypeList<>>: args not passed
```

Fix: pass each external, in the order the composition lists them: `A app(args);`. A
`const` object doesn't match; pass a non-const one.

### Boot and choices

[Choices](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building) are made once
the components of `keel::boot<...>` are constructed; only the options picked are built. A
component in the main list or `keel::boot<...>` is always there; in an option, exactly when
that option is picked.

**`NotInEveryRun<C, T, Choice>`** (29). `C` requires `T` (for `keel::all<T>`, at least one
provider), and `T`, or every provider of it, is in options of `Choice` that may not be
picked when `C` is there.

```cpp
struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&);
};
struct Dashboard {
    using dependencies = keel::uses<Uplink>;
    explicit Dashboard(dependencies);
};
using A = App<keel::boot<Config>, Dashboard, UplinkChoice>;  // NotInEveryRun<Dashboard, Uplink, UplinkChoice>
```

Fix: use `keel::optional<T>` (or `keel::optional<keel::all<T>>`) and handle `nullptr`
(none); put `T` or a provider of it in every option of `Choice` (a do-nothing one, if that
is correct); or list it in the main list. A component inside an option may require what the
same option brings.

**`BootDependsOnMain<C, T>`** (30). `C` is in `keel::boot<...>`, which comes up before anything
else, and depends on `T`, which is (or is provided by) a component outside it.

Fix: move `T` into `keel::boot<...>` too, if a choice needs it, or move `C` out.

**`BootNotNeeded<C>`** (31). `C` is in `keel::boot<...>`, but no choice's `choose()` reads it,
directly or through its dependencies. That includes every boot component of a composition
without a choice. Reported only when there is no other error.

Fix: move `C` to the main list. `keel::boot<...>` holds what the choices need, and only
that.

**`BootListedTwice<>`** (32). `keel::boot<...>` appears more than once. Fix: list every boot
component in one `keel::boot<...>`.

**`BadChoose<Choice>`** (33). `Choice` has no usable `static selection choose(const T&...)`:
missing, not static, a template, overloaded, returning something other than `selection`,
or with a parameter that isn't a `const` reference (`Config&` is rejected too: `choose()`
only reads).

```cpp
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static bool choose(const Config&);  // BadChoose<StorageChoice>: must return selection
};
```

Fix: `static selection choose(const T&...)`, returning `select<Option>()`.

**`ChooseReadsOutsideBoot<Choice, T>`** (34). `choose()` takes `T`, and `T` isn't a component of
`keel::boot<...>` or an external (nor provided by exactly one of them). Choices are made
before anything else is built.

Fix: list `T` (or its provider) in `keel::boot<...>`.

**`InvalidOption<Choice, Option>`** (35). An option is listed twice, or is itself a
`keel::choice`, a `keel::boot<...>` or a `keel::external<T>`. Fix: an option is a
component, a `keel::bundle<...>` of components, or `keel::none`, each listed once.

**`MisplacedChoice<Choice>`** (46). `Choice` is in a place where keel doesn't make choices:
inside an option of another choice (choices don't nest), in `keel::boot<...>`, or it
doesn't derive from `keel::choice<...>` publicly.

```cpp
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&);
};
struct StorageOrNone : keel::choice<keel::bundle<StorageChoice>, keel::none> {
    static selection choose(const Config&);
};
using A = App<keel::boot<Config>, StorageOrNone>;  // MisplacedChoice<StorageChoice>
```

Fix: list the choice in the composition, or in a `keel::bundle<...>` listed there, and
derive from `keel::choice<...>` publicly. For a decision that depends on another one, make
a single choice whose options are the combinations, with a `choose()` that reads both
settings.

**`EmptyChoice<Choice>`** (49). `Choice` derives from `keel::choice<>`: it has no options.
Fix: list at least one; `keel::none` is the option of building nothing.

**`TooManyOptions<Choice>`**. `Choice` has more than 64 options. Fix: use fewer options;
split the decision into independent choices if it is really several.

**`ListedAndOption<Choice, C>`** (36). `C` is in an option of `Choice` and also in the main list
or `keel::boot<...>`, where it is always built. Fix: keep one: in the option if it should
exist only when the option is picked.

**`select<X>()` with an `X` that isn't an option** (38). A `static_assert` in `select`:
`keel: select<Option>() needs one of this keel::choice's options, as listed`. Fix: select an
option as it is listed in `keel::choice<...>` (the bundle, not one of its components).

### The composition root

**`NotInApp<T>`** (21). `app.get<T>()` or `app.find<T>()` for a `T` that is neither a component
(or external) of the app nor provided by one.

Fix: compose it. A component that derives from `T` must also declare it,
`using provides = keel::implements<T>;`.

**`AmbiguousInterface<I, TypeList<Providers...>>`** (22). `app.get<I>()` or `app.find<I>()`, and
several components that can exist together provide `I`.

Fix: get a specific one by its own type (if `I` itself is one of them, compose only one),
or make them options of one `keel::choice<...>`.

**`RunTargetNotComposed<C, F>`** (23). `run(&C::f)`, and `C` is neither a component of the app
nor provided by one. An inherited member function names its base class: `&Server::serve`
may be `&Loop::serve`.

Fix: compose `C`; for an inherited member, declare the base,
`using provides = keel::implements<Base>;`, or call it from a lambda.

**`RunTargetAmbiguous<I, TypeList<Providers...>>`** (24). `run(&I::f)`, and several components
provide `I`.

Fix: call it from a lambda on the one you want, or make them options of one
`keel::choice<...>`.

**`RunTargetNotInEveryRun<C, Choice>`** (37). `run(&C::f)`, and `C` exists only when some
options of `Choice` are picked. Fix: call it from a lambda that looks it up first
(`app.find<C>()` returns `nullptr` when it isn't built), or run a member function of a
component that is always there.

**`RunTargetNotCallable<F>`** (25). `run(&C::f)`, and `f` can't be called on a `C&` with no
arguments (it takes parameters, or is `&&`-qualified).

Fix: wrap the call in a lambda that passes the arguments.

**`RunNotCallable<Fn>`** (26). `run(fn)`, and `fn` can be called neither with no arguments nor
with the app. Fix: take nothing, or take the app (`ServerApp&`).

**`NotAnApp<T>`** (27). `keel::run<T>(...)` with a `T` that isn't a `keel::app<...>`. Fix:
`keel::run<keel::app<...>>`, usually through an alias.

**A stage the app doesn't have.** `keel::testing::up<S>(app)` or `down<S>(app)` with an `S`
that isn't one of the app's stages: a `static_assert`,
`keel: the stage isn't one of this app's stages`.

**`require_valid`** (28). A failing `static_assert(keel::require_valid<...>)` fails on the
mistake's own named assertion (`static assertion failed due to requirement
'fixed<keel::detail::MissingDependency<Server, Logger>>'`), not on the guard's
`static_assert`.

## At runtime: `keel::error`

`keel::error` derives from `std::logic_error`. Every message starts with `keel:`. It is
thrown for:

| Situation | Message (example) |
|---|---|
| the root asks for a component of an option that wasn't picked | `keel: get<Tls>(): not part of this run (it is in an option that wasn't picked)` |
| `run()` a second time (also after a failed one), or while a stage is up through `keel::testing` | `keel: run() can be called once per app, with no stage up` |
| `keel::testing::up<S>` when `S` isn't the app's next stage | `keel: testing::up<Home>(): stages come up one at a time, in the app's order; it isn't the next one` |
| `keel::testing::up<S>` after `run()` | `keel: testing::up after run(): an app's stages come up once` |
| `keel::testing::down<S>` when `S` isn't the last stage up | `keel: testing::down<Home>(): stages go down one at a time, in reverse order; it isn't the last one up` |

No dependency problem is left to startup: which option a choice picks is up to its
`choose()`, and what that throws propagates unchanged, after the usual
[rollback](lifecycle.md#failures-during-startup). A thread for an `own_thread` component
that can't be created fails startup with `std::system_error`, not `keel::error`. Exceptions
thrown by your own components propagate unchanged, after the rollback.
