# Errors

[keel](../README.md) › docs › Errors

## At compile time

Each mistake produces **one** error. The diagnostic is a class template named after the
mistake, and its template arguments name the types involved. With Clang, the first line
already says it:

```
error: static assertion failed due to requirement 'fixed<keel::detail::MissingDependency<Server, Logger>>':
keel: missing dependency: the Component in MissingDependency<Component, Dependency> needs Dependency, and
no composed component is or provides it.
```

and the notes below it end with the line of your code that composed the App. Read the message as a sentence with the
template parameters filled in: `Server` needs `Logger`.

"One error" is per mistake *and* per place that runs into it: two components that both
depend on an ambiguous interface give two errors, like an undeclared variable used twice.
A mistake in a component's own list (a duplicate, an invalid entry) suppresses the errors
its accessors would add for that type, so the list is the one error.

[`examples/compile_errors.cpp`](../examples/compile_errors.cpp) triggers each diagnostic
below: build it with `-DKEEL_ERROR=N` (the numbers in the headings).

### The `compose<...>` list

**`NotAComponent<T>`** (1). `T` is in `compose<...>` but doesn't derive publicly, and once,
from `keel::Component<...>`, or isn't defined at that point.

```cpp
struct Settings {};
keel::compose<Settings, Config>();  // NotAComponent<Settings>
```

Fix: derive from `keel::Component<...>`, include the definition, or remove it. (A
`keel::Bundle` is expanded only when listed as is: not `const`, not through a class
derived from it.)

**`DuplicateComponent<T>`** (2). `T` is listed more than once, counting the contents of
bundles.

```cpp
using Core = keel::Bundle<Config, Logger>;
using Diagnostics = keel::Bundle<Logger>;
keel::compose<Core, Diagnostics>();  // DuplicateComponent<Logger>
```

Fix: list it once. For overlapping groups, make the shared part its own bundle.

**`AbstractComponent<T>`** (3). `T` has a pure virtual function, so it can't be created.

Fix: compose the concrete subclass. If others depend on `T`, let `T` provide itself
(`class T : public keel::Component<...>, public keel::Provides<T>`) so the subclass is
found as `T`.

**`EmptyComposition<>`** (4). `compose<>()`, or only empty bundles. Fix: list a component.

**`DuplicateBundle<B>`** (5). The bundle `B` is reached twice: listed twice, or also inside
another bundle.

```cpp
using Core = keel::Bundle<Config, Logger>;
using Service = keel::Bundle<Core, DiskStorage>;
keel::compose<Core, Service>();  // DuplicateBundle<keel::Bundle<Config, Logger>>
```

Fix: list it once.

### A component's list

**`MissingDependency<C, D>`** (6). `C` requires `D`, and no composed component is or
provides `D`.

```cpp
class Server : public keel::Component<Logger> {};
keel::compose<Server, Config>();  // MissingDependency<Server, Logger>
```

Fix: compose `D` (or a provider of it), or make the dependency `keel::Optional<D>`.

**`DependencyCycle<TypeList<...>>`** (7). The listed components depend on each other in a
cycle. Only the components *on* a cycle are named, not those that merely depend on it.

```cpp
class Q;
class R;
class P : public keel::Component<Q> {};
class Q : public keel::Component<R> {};
class R : public keel::Component<P> {};
class Outside : public keel::Component<P> {};
keel::compose<Outside, P, Q, R>();  // DependencyCycle<TypeList<P, Q, R>>
```

Fix: break the cycle. Usually one direction is a call that should be a callback or an
interface owned by the lower component, or two components that should be one. Every kind
of entry orders (required, `Optional`, `After`, `All`), so each can close a cycle.

A component that provides `I` and lists `I` in any form (`I`, `Optional<I>`, `After<I>`,
`All<I>`, `Optional<All<I>>`, `After<All<I>>`) depends on itself:
`DependencyCycle<TypeList<C>>`, whatever the other providers of `I` (with a second
provider it is a cycle, not `AmbiguousDependency`). Its subclasses inherit both. So does
`After<C>` in `C` itself. An aggregator of `I` provides
another interface instead (see
[Collections](dependencies.md#collections-keelalli-and-keeloptionalkeelalli)):

```cpp
class AllChecks : public keel::Component<keel::All<HealthCheck>>, public keel::Provides<HealthCheck>,
                  public HealthCheck {};
keel::compose<AllChecks, Database>();  // DependencyCycle<TypeList<AllChecks>>

class HealthSummary : public keel::Component<keel::All<HealthCheck>>, public keel::Provides<HealthReport>,
                      public HealthReport {};  // fine
```

**`InvalidDependency<C, Entry>`** (8). An entry of a component's list isn't a dependency:

- a keel marker that is a base class: `keel::Provides<I>`, `keel::AsyncInit`,
  `keel::AsyncStart`. Fix: inherit it next to `keel::Component<...>`:
  `class S3Storage : public keel::Component<>, public keel::Provides<Storage>, public Storage`.
  Dependents of `I` get no second error.
- a `keel::Bundle<...>`. Fix: list the components it uses, each on its own; a bundle only
  groups components for `compose<...>`.
- `keel::All<keel::Optional<I>>`. Fix: write `keel::Optional<keel::All<I>>` for a list that
  may be empty.
- a type no dependency can name: not a class, `const` or `volatile`, a reference, or itself
  a marker (`keel::Optional<keel::AsyncInit>`, `keel::After<keel::Optional<I>>`, ...). Fix: name
  the plain class, e.g. `keel::Optional<Metrics>`. A dependency is accessed as `T&` or `T*`
  already; constness is up to the code that uses it.

```cpp
class Server : public keel::Component<keel::Optional<const Metrics>> {};  // InvalidDependency<Server, keel::Optional<const Metrics>>
```

Several invalid entries about one type (`keel::After<Core>` and `Core`, or the same entry
twice) are one error, at the first. A lookup of that type adds no error; lookups of other
types are checked as usual.

**A dependency listed twice** (9). `T`, `Optional<T>`, `After<T>`, `All<T>`,
`Optional<All<T>>` and `After<All<T>>` all name `T`; two of them in one list is an error.

```cpp
class Server : public keel::Component<Logger, keel::Optional<Logger>> {};
// keel: a dependency is listed twice in keel::Component<...> (T, keel::Optional<T>, ...)
```

Fix: keep the one entry that says what you mean.

### Interfaces and collections

**`NotDerivedFromInterface<C, I>`** (10). `C` derives from `keel::Provides<I>`, but
doesn't derive from `I` publicly and unambiguously, or `I` isn't defined at that point.

```cpp
class Archive : public keel::Component<>, public keel::Provides<Storage> {};  // forgot ", public Storage"
class Service : public keel::Component<Storage> {};
keel::compose<Service, Archive>();  // NotDerivedFromInterface<Archive, Storage>
```

Fix: derive publicly from `I`.

keel can't list a class's base classes (C++20 has no reflection), so it checks a
`keel::Provides<I>` only when something refers to `I`: a
dependency of a composed component, or the root's `getComponent<I>()` or `run(&I::f)`. A
provider of an interface nothing uses isn't checked. The error is reported once per
mistaken provider, at the first dependency on `I` (in `compose<...>` order), and the other
dependencies on `I` aren't reported as missing or ambiguous: that follows from the mistake.
`InaccessibleBase` (11) on a `keel::Provides<I>` base works the same way.

**`InaccessibleBase<C, Base>`** (11). `C` derives from one of keel's base classes
(`keel::Provides<I>`, `keel::AsyncInit`, `keel::AsyncStart`) privately (the default for a `class`), protectedly, or more than once
(itself and through a base that has it already), so keel can't see it.

```cpp
class S3Storage : public keel::Component<>, keel::Provides<Storage>, public Storage {};
class Service : public keel::Component<Storage> {};
keel::compose<Service, S3Storage>();  // InaccessibleBase<S3Storage, keel::Provides<Storage>>
```

Fix: derive from it publicly, once; if a base class already derives from it, don't derive
from it again (a subclass inherits it). `keel::AsyncInit` and `keel::AsyncStart` are
checked for every composed component; `Provides<I>` only for an `I` something refers to.

**`AmbiguousDependency<C, I, TypeList<Providers...>>`** (12). `C` needs one `I` (it lists
`I`, `Optional<I>` or `After<I>`), and several components that are or provide it can exist
at the same time: several in the main list, or one there and one in an option. (If `C` is
one of them, it is a `DependencyCycle` instead.) Providers in different options of one
choice are fine: only one is built.

```cpp
class Service : public keel::Component<Storage> {};
keel::compose<Service, DiskStorage, MemoryStorage>();
// AmbiguousDependency<Service, Storage, TypeList<DiskStorage, MemoryStorage>>
```

Fix, depending on what you mean: compose only one; depend on the one you want by its
own type (or a [role interface](patterns.md#picking-one-of-several-providers-role-interfaces));
use every provider with `keel::All<I>` (come after every provider with
`keel::After<keel::All<I>>`); or let configuration choose: make them options of one
`keel::Choice<...>` (or create the configured one in a single component: see
[Decisions at runtime](runtime-decisions.md)).

**`UndeclaredProvider<C, T, Derived>`** (13). `C` depends on `T` (required, `Optional`,
`After`, `All`, `Optional<All>` or `After<All>`), and `Derived` derives from `T` without
providing it.
keel matches exact types, so `Derived` would never be found: a missing dependency, or a
component silently left out of `All<T>`.

```cpp
class PrometheusMetrics : public keel::Component<>, public Metrics {};
class Server : public keel::Component<Metrics> {};
keel::compose<Server, PrometheusMetrics>();  // UndeclaredProvider<Server, Metrics, PrometheusMetrics>

class Clock : public keel::Component<> {};
class FakeClock : public Clock {};
class Service : public keel::Component<Clock> {};
keel::compose<Service, FakeClock>();  // UndeclaredProvider<Service, Clock, FakeClock>
```

Fix: derive `Derived` from `keel::Provides<T>` too (`public keel::Provides<T>`); if `T` is
itself a component, compose `T`, or derive `T` from `keel::Provides<T>`
(`class Clock : public keel::Component<>, public keel::Provides<Clock>`) so that its
subclasses inherit it; or depend on `Derived`.

**`MissingProvider<C, I>`** (14). `C` lists `keel::All<I>`, which needs at least one
provider, and no composed component is or provides `I`.

Fix: compose a provider, or depend on `keel::Optional<keel::All<I>>` if none is fine.

**`keel::Provides<I>` with an `I` no dependency could name** (`keel::Provides<const
Storage>`, `keel::Provides<int>`, a reference or a keel marker). It is rejected where the
component is constructed, with the message `keel::Provides<I> needs an interface I that a
dependency could name`. `I` may
be incomplete (forward-declared). `keel::isValid` doesn't see it. Fix: name the plain
class: `keel::Provides<Storage>`.

### Inside a component

These fire where the component's code is compiled, composed or not. The message says which
accessor to use instead.

| Mistake (number) | Message (shortened) | Fix |
|---|---|---|
| `getComponent<T>()` for a `T` the list doesn't name (15) | `getComponent<T>() requires T to be listed in this component's keel::Component<...>` | list `T` |
| `getComponent<T>()` on `Optional<T>` (16) | `T is declared keel::Optional<T>; use findComponent<T>(), which may return nullptr` | `findComponent<T>()` |
| `getComponent<T>()` on `After<T>` (17) | `T is declared keel::After<T>, which is ordering only; replace it with T to use T` | list `T` instead |
| `findComponent<T>()` on a required `T` (18) | `T is a required dependency; use getComponent<T>(), which never returns nullptr` | `getComponent<T>()` |
| `findComponent<T>()` without `Optional<T>` | `findComponent<T>() requires keel::Optional<T> in this component's keel::Component<...>` | list `Optional<T>` |
| `getAll<I>()` on a required `I` (19), `Optional<I>` or `After<I>` | `I is a required dependency (one provider); use getComponent<I>(), or replace it with keel::All<I> ...` | `getComponent`/`findComponent`, or list `All<I>` |
| `getAll<I>()` without `All<I>` | `getAll<I>() requires keel::All<I> or keel::Optional<keel::All<I>> ...` | list one of them |
| `getComponent<T>()`/`findComponent<T>()` on `All<T>` | `T is declared keel::All<T> or keel::Optional<keel::All<T>>; use getAll<T>()` | `getAll<T>()` |
| any accessor on `After<All<T>>` | `T is declared keel::After<keel::All<T>>, which is ordering only; replace it with keel::All<T> ...` | list `All<T>` (or `Optional<All<T>>`) and use `getAll<T>()` |
| `getComponent<keel::AsyncInit>()` (also `Provides<I>`, `AsyncStart`; any accessor) | `keel::Provides<I>, keel::AsyncInit and keel::AsyncStart are base classes, not dependencies` | nothing to look up |
| `stop()` or `deinit()` without `noexcept` (20) | the compiler's own: `exception specification of overriding function is more lax than base version` | add `noexcept` |

### The composition root

**`NotInApp<T>`** (21). `app.getComponent<T>()` for a `T` that is neither a component of
the App nor provided by one.

Fix: compose it. A component that derives from `T` must also derive from
`keel::Provides<T>`. If a provider derives from `keel::Provides<T>` but can't be used as
a `T`, and no component depends on `T`, the
error is the provider's own (10 or 11) instead, here and for `run(&T::f)`.

**`AmbiguousInterface<I, TypeList<Providers...>>`** (22). `app.getComponent<I>()`, and
several components provide `I`.

Fix: get a specific one by its own type, or make them options of one `keel::Choice<...>`.

**`RunTargetNotComposed<C, F>`** (23). `run(&C::f)`, and `C` isn't composed nor provided.
An inherited member function names its base class: `&Server::serve` may be
`&Loop::serve`.

Fix: compose `C`; for an inherited member, derive the component from
`keel::Provides<Base>` too, or call it from a lambda.

**`RunTargetAmbiguous<I, TypeList<Providers...>>`** (24). `run(&I::f)`, and several
components provide `I`.

Fix: call it from a lambda on the one you want, or make them options of one
`keel::Choice<...>`.

**`RunTargetNotCallable<F>`** (25). `run(&C::f)`, and `f` can't be called on a `C&` with no
arguments (it takes parameters, or is `&&`-qualified).

Fix: wrap the call in a lambda that passes the arguments.

**`RunNotCallable<Fn>`** (26). `run(fn)`, and `fn` can be called neither with no arguments
nor with the App. Fix: take nothing, or take the App (`ServerApp&`).

**`NotAnApp<T>`** (27). `keel::run<T>(...)` with a `T` that isn't a `keel::App<...>`. Fix:
`keel::run<keel::App<...>>`, usually through an alias.

**`requireValid`** (28). A failing `static_assert(keel::requireValid<...>)` fails on the
mistake's own named assertion (`static assertion failed due to requirement
'fixed<keel::detail::MissingDependency<Server, Logger>>'`), not on the guard's `static_assert`.

### Boot and choices

[Choices](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building) are made once
the components of `keel::Boot<...>` are initialized; only the options picked are built. A
component in the main list or `keel::Boot<...>` is always there; in an option, exactly when
that option is picked.

**`NotInEveryRun<C, T, Choice>`** (29). `C` requires `T` (for `keel::All<T>`, at least one
provider), and `T`, or every provider of it, is in options of `Choice` that may not be
picked when `C` is there.

```cpp
struct UplinkChoice : keel::Choice<Uplink, keel::None> { static Pick choose(const Config&); };
class Dashboard : public keel::Component<Uplink> {};
keel::compose<keel::Boot<Config>, Dashboard, UplinkChoice>();  // NotInEveryRun<Dashboard, Uplink, UplinkChoice>
```

Fix: depend on `keel::Optional<T>` (or `keel::Optional<keel::All<T>>`) and handle `nullptr`
(none); put `T` or a provider of it in every option of `Choice` (a do-nothing one, if that is
correct); or list it in the main list. A component inside an option may require what the
same option brings.

**`BootDependsOnMain<C, T>`** (30). `C` is in `keel::Boot<...>`, which comes up first, and
depends on `T`, which is (or is provided by) a component outside it.

Fix: move `T` into `keel::Boot<...>` too, if a choice needs it, or move `C` out.

**`BootNotNeeded<C>`** (31). `C` is in `keel::Boot<...>`, but no `choose()` reads it,
directly or through its dependencies. Also every boot component of an App without a choice.
Reported only when there is no other error.

Fix: move `C` to the main list. `keel::Boot<...>` holds what the choices need, and only that.

**`BootListedTwice<>`** (32). Fix: list every boot component in one `keel::Boot<...>`.

**`BadChoose<Choice>`** (33). `Choice` has no usable `static Pick choose(...)`: missing, not
static, a template, overloaded, returning something other than `Pick`, or with a parameter
that isn't a reference.

```cpp
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static bool choose(const Config&);  // BadChoose<StorageChoice>: must return Pick
};
```

Fix: `static Pick choose(const T&...)`, returning `pick<Option>()`.

**`ChooseReadsOutsideBoot<Choice, T>`** (34). `choose()` takes `T`, and `T` isn't a
component of `keel::Boot<...>` (nor provided by exactly one there).

Fix: list `T` (or its provider) in `keel::Boot<...>`.

**`InvalidOption<Choice, Option>`** (35). An option is listed twice, or is itself a
`keel::Choice` or `keel::Boot<...>`. Fix: an option is a component, a `keel::Bundle<...>`
of components, or `keel::None`, each listed once.

**`ListedAndOption<Choice, C>`** (36). `C` is in an option of `Choice` and also in the main
list or `keel::Boot<...>`, where it is always built. Fix: keep one.

**`RunTargetNotInEveryRun<C, Choice>`** (37). `run(&C::f)`, and `C` exists only when some
options of `Choice` are picked. Fix: call it from a lambda that looks it up first
(`app.getComponent<C>()` throws `keel::Error` when it isn't built), or run a member function
of a component that is always there.

**`pick<X>()` with an `X` that isn't an option** (38). A `static_assert` in `pick`: `keel:
pick<Option>() needs one of this keel::Choice's options, as listed`. Fix: pick an option as
it is listed in `keel::Choice<...>` (the bundle, not one of its components).

## At runtime: `keel::Error`

`keel::Error` derives from `std::logic_error`. Every message starts with `keel:`. It is
thrown for:

| Situation | Message (example) |
|---|---|
| a lookup from a constructor | `keel: getComponent<Logger>() called before the component was part of an application (from its constructor?) ...` |
| a lookup before `App::init()`, or after the caller's own `deinit()` | `keel: Server used Logger before init()` / `... after its deinit()` |
| a lookup of a dependency that isn't initialized (yet, or any more) | `keel: Server used Logger before it was initialized` / `... after it was deinitialized` |
| the root asks for a component outside `keel::Boot<...>` before `init()` (an App with choices) | `keel: getComponent<Publisher>(): built by init(), after the choices; call it after init()` |
| the root asks for a component of an option that wasn't picked | `keel: getComponent<Tls>(): not part of this run (it is in an option that wasn't picked)` |
| `init()` twice, or `run()` after `init()` | `keel: init() can be called only once per App` |
| `start()` before `init()` (or while it runs), while `start()` runs, twice, after `stop()`, after a failed startup, after `deinit()` | `keel: start() called before init()`, ... |
| `disableAsyncForDebugging()` after `init()` | `keel: disableAsyncForDebugging() must be called before init()` |

No dependency problem is left to `init()`: which option a choice picks is up to its
`choose()`, and what that throws propagates unchanged, after the usual
[rollback](lifecycle.md#failures-during-startup). A thread for an async component
that can't be created fails startup with `std::system_error`, not `keel::Error`. Exceptions thrown by your own
components propagate unchanged, after the rollback.
