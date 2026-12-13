# Dependencies and interfaces

[keel](../README.md) › docs › Dependencies and interfaces

A component declares what it **uses** in `using dependencies = keel::uses<...>`, what it
only **comes after** in `using ordering = keel::after<...>`, and the interfaces it **is**
in `using provides = keel::implements<...>`:

| In `keel::uses<...>` | Meaning | Constructor reads it with |
|---|---|---|
| `T` | **Required.** `T` must be composed; it comes first. | `d.get<T>()`: `T&` |
| `keel::optional<T>` | **Optional.** Used if built; it comes first if so. | `d.find<T>()`: `T*`, `nullptr` if absent (or in an option not picked) |
| `keel::all<I>` | **Every** provider of `I`, **at least one**. | `d.all<I>()`: `std::span<I* const>`, never empty |
| `keel::optional<keel::all<I>>` | Every provider of `I`, **possibly none**. | `d.all<I>()`, possibly empty |

| In `keel::after<...>` | Meaning |
|---|---|
| `T` | **Ordering only.** Come after `T` if `T` is built. No access. |
| `keel::all<I>` | **Ordering only**, after every provider of `I` that is built, possibly none. |

| Declaration | Meaning |
|---|---|
| `using provides = keel::implements<I...>;` | This component **implements the interfaces `I...`** (and derives from each publicly). Others can depend on `I`. |

"Comes first" means constructed before this component, brought up in each stage before it,
brought down after it, and destroyed after it.

**One entry per type.** `T`, `optional<T>`, `all<T>` and `optional<all<T>>` in
`keel::uses<...>`, and `T` and `all<T>` in `keel::after<...>`, all name `T`: two of them
in one class is `DuplicateDependency<C>`. Each entry has exactly one accessor, and the wrong
one is a compile error that names the right one: `d.get<T>()` on an `optional<T>` says to
use `d.find<T>()`.

## The `dependencies` parameter

A class that declares `using dependencies = keel::uses<...>` has a public constructor that
takes it, `explicit C(dependencies d)`. keel builds the value from the components it
constructed and passes it in. The constructor reads what it needs and keeps it:

```cpp
class Planner {
public:
    using dependencies = keel::uses<Map, Logger, keel::optional<Imu>, keel::all<Sensor>>;

    explicit Planner(dependencies d)
        : map_(d.get<Map>()), log_(d.get<Logger>()), imu_(d.find<Imu>()), sensors_(d.all<Sensor>()) {}

private:
    Map& map_;
    Logger& log_;
    Imu* imu_;                               // nullptr: no Imu in this build
    std::span<Sensor* const> sensors_;
};
```

- **Exactly what was declared.** `d.get<T>()` for a `T` that isn't listed, or the wrong
  accessor for an entry, is a `static_assert` in the constructor.
- **What the constructor gets stays valid.** The references and pointers refer to
  components that outlive this one. The arrays behind the spans belong to keel and live as
  long as the component.
- **Copying `d` is cheap** (references, pointers and spans), so a class may keep it as a
  member instead.
- **Tests build it by hand.** `keel::uses<E...>` is constructible from one value per entry,
  in order: `T&` for `T`, `T*` for `optional<T>`, `std::span<I* const>` for `all<I>` and
  `optional<all<I>>`. So `Planner p({map, log, nullptr, {}});` constructs a `Planner` with
  fakes, without an app.
- **`keel::after<...>` doesn't go in it.** `keel::uses<A, keel::after<B>>` is the compile
  error `OrderingInUses<C, keel::after<B>>` where the class is composed: ordering has its
  own declaration, and gives no access.
- **The alias is `keel::uses<...>` itself**, not a class derived from it
  (`WrongDeclaration`). Deriving is for the traits of
  [classes you can't change](#classes-you-cant-change).

A class without `dependencies` is default-constructed, unless its dependencies are declared
from outside ([Classes you can't change](#classes-you-cant-change)).

## Required: `T`

```cpp
class Router {
public:
    using dependencies = keel::uses<Database, Logger>;
    explicit Router(dependencies d) : db_(d.get<Database>()) {}

private:
    Database& db_;
};
```

`Database` must be composed (else `MissingDependency<Router, Database>`) and is constructed
before `Router`. It can't be a component that exists only when some option of a
[choice](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building) is picked:
that is a compile error, `NotInEveryRun<Router, Database, Choice>`. A required dependency is
always there.

## Optional: `keel::optional<T>`

For a dependency the component can live without: metrics, tracing, a cache.

```cpp
class HttpServer {
public:
    using dependencies = keel::uses<Router, keel::optional<Metrics>>;
    explicit HttpServer(dependencies d) : metrics_(d.find<Metrics>()) {}

    void onRequest() {
        if (metrics_ != nullptr) metrics_->count("request");
    }

private:
    Metrics* metrics_;  // nullptr if Metrics isn't built
};
```

If `Metrics` is composed, it comes before `HttpServer`. If it isn't, or if it is in an
option of a choice that wasn't picked, `find` returns `nullptr` and the application runs
without it.

## Ordering only: `keel::after`

For "must come after, but doesn't use it". The server must not start before the database
migrations have run, but it never calls the migrations component:

```cpp
class Migrations {
public:
    using dependencies = keel::uses<Database>;
    explicit Migrations(dependencies d);  // runs the schema migrations
};

class HttpServer {
public:
    using dependencies = keel::uses<Router>;
    using ordering = keel::after<Migrations>;  // order only
    using lifecycle = keel::stages<keel::start_stop>;

    explicit HttpServer(dependencies d);
    void start();  // listen: only after the Migrations constructor has run
    void stop() noexcept;
};
```

`keel::after<T>` gives no access: nothing in `d` names `Migrations`. It orders construction,
every stage and destruction. If `T` isn't composed, nothing happens, like systemd's
`After=`. A type in `keel::after<...>` may stay forward-declared.

For an interface `I`, `keel::after<I>` names one `I`, like `I` and `optional<I>`: it comes
after the provider of `I`, and two providers are `AmbiguousDependency` (unless they are in
different options of one choice: then it comes after the one built). To come after every
provider, write `keel::after<keel::all<I>>`; no provider is fine there too. A provider of
`I` can't list either (a cycle, see [Collections](#collections-keelalli-and-keeloptionalkeelalli)).

## Interfaces: `keel::implements`

A component can depend on an **interface** instead of a concrete class. The interface is a
plain class, not a component. A component that implements it derives from it publicly and
says so:

```cpp
struct Storage {  // the interface: plain C++
    virtual ~Storage() = default;
    virtual void put(const std::string& key, const std::string& value) = 0;
};

class DiskStorage : public Storage {
public:
    using dependencies = keel::uses<Config>;
    using provides = keel::implements<Storage>;

    explicit DiskStorage(dependencies d);
    void put(const std::string& key, const std::string& value) override;
};

class Service {  // depends on the interface
public:
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies d) : storage_(d.get<Storage>()) {}

private:
    Storage& storage_;
};

using App = keel::app<keel::composition<Service, DiskStorage, Config>>;
```

- A dependency on plain `Storage` (required or `optional`) means "**the** storage": the
  composition must have one provider. With two, it is `AmbiguousDependency`, unless the
  providers are in different options of one
  [choice](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building), so that
  only one is built, or the dependent asks for a specific one through a
  [role interface](patterns.md#picking-one-of-several-providers-role-interfaces).
- Several providers of an interface are fine in themselves. A component that wants all of
  them uses `keel::all<I>` (below). The error appears only where one `I` is needed (`I`,
  `optional<I>` or `after<I>`).
- A component may provide several interfaces: `keel::implements<Storage, HealthCheck>`.
- It must derive publicly and unambiguously from each one, else
  `NotDerivedFromInterface<C, I>`, checked for every composed component.

This is how you swap implementations without touching the components that use them:
production composes `DiskStorage`, a test composes `FakeStorage` (see
[Testing](inspection-and-testing.md#testing-with-a-smaller-app)).

### Dependencies match by exact type

A dependency on `T` resolves to the component `T`, or to one that lists `T` in its
`provides`. Nothing else: keel doesn't look for a class that happens to derive from `T`.
When one does, that is almost always a forgotten `provides`, so keel reports it:

```cpp
class PrometheusMetrics : public Metrics {};  // no `using provides = keel::implements<Metrics>;`
class Server {
public:
    using dependencies = keel::uses<Metrics>;
    explicit Server(dependencies d);
};

using App = keel::app<keel::composition<Server, PrometheusMetrics>>;  // UndeclaredProvider<Server, Metrics, PrometheusMetrics>
```

The same applies to `optional<T>` and `after<T>`, which would otherwise silently find
nothing.

### Substituting a subclass for a component

Nested aliases are inherited. To replace a component by a subclass (a fake clock in a
test), let the component provide itself; its subclasses then provide it too:

```cpp
class Clock {
public:
    using provides = keel::implements<Clock>;
    virtual ~Clock() = default;
    virtual long now() const;
};
class FakeClock : public Clock {
public:
    long now() const override { return 42; }
};

class Service {
public:
    using dependencies = keel::uses<Clock>;
    explicit Service(dependencies d);
};

using Test = keel::app<keel::composition<Service, FakeClock>>;  // Service's Clock is the FakeClock
```

Without `provides` in `Clock`, composing `FakeClock` in its place is
`UndeclaredProvider<Service, Clock, FakeClock>`. With it, composing both `Clock` and
`FakeClock` is ambiguous, as for any interface. A subclass of a component with
`dependencies` inherits the alias too, and takes it in its constructor (`using
Base::Base;` is enough).

## Collections: `keel::all<I>` and `keel::optional<keel::all<I>>`

For plug-in style lists: routes, health checks, sensors, subcommands, per-frame systems.

```cpp
struct HealthCheck {
    virtual ~HealthCheck() = default;
    virtual bool healthy() const = 0;
};

class Database : public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    bool healthy() const override;
};
class Cache : public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    bool healthy() const override;
};

class HealthEndpoint {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies d) : checks_(d.all<HealthCheck>()) {}

    bool allHealthy() const {
        for (const HealthCheck* check : checks_) {
            if (!check->healthy()) return false;
        }
        return true;
    }

private:
    std::span<HealthCheck* const> checks_;
};
```

- **`all<I>` means "all of them, and at least one".** A health endpoint with nothing to
  check, or sensor fusion with no sensors, is a composition mistake, so no provider is a
  compile error: `MissingProvider<HealthEndpoint, HealthCheck>`.
- **`optional<all<I>>` means "all of them, possibly none"**, for plugins that may or may
  not be installed:

  ```cpp
  class PluginMenu {
  public:
      using dependencies = keel::uses<keel::optional<keel::all<Plugin>>>;
      explicit PluginMenu(dependencies d) {
          for (Plugin* plugin : d.all<Plugin>()) addEntry(*plugin);  // may be empty
      }

  private:
      void addEntry(Plugin&);
  };
  ```

- `d.all<I>()` returns the providers built, **in construction order**: each after the
  ones it depends on. A game loop that updates `all<System>` updates input before physics
  before rendering, if that's how they depend on each other. The span stays valid for the
  component's life.
- Every provider comes before the component that lists the collection.
- **A provider of `I` can't list `I` in any form.** It would be in its own list, and come
  after itself: `DependencyCycle<TypeList<C>>`. The same goes for every entry on `I` (`I`,
  `optional<I>`, `all<I>`, `optional<all<I>>`, `after<I>`, `after<all<I>>`), whatever the
  other providers, and for a subclass that inherits both. "After the other providers of my
  own interface" can't be written either. An aggregator (a summary of all the health
  checks) provides another interface:

  ```cpp
  struct HealthReport {
      virtual ~HealthReport() = default;
      virtual bool allHealthy() const = 0;
  };

  class HealthSummary : public HealthReport {
  public:
      using dependencies = keel::uses<keel::all<HealthCheck>>;
      using provides = keel::implements<HealthReport>;
      explicit HealthSummary(dependencies d);
      bool allHealthy() const override;  // asks every HealthCheck
  };
  ```

  What needs the summary depends on `HealthReport`; what is one more check provides
  `HealthCheck`.
- Providers in options of a
  [choice](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building) that
  weren't picked are left out. So that an `all<I>` is never empty, some provider must be
  there in every run, else it is a compile error:
  `NotInEveryRun<HealthEndpoint, HealthCheck, Choice>`. `optional<all<I>>` has no such
  rule.
- **Nothing is left out silently.** A composed class that derives from `I` without
  providing it would be missing from the list, so it is a compile error:
  `UndeclaredProvider<HealthEndpoint, HealthCheck, Cache>`.
- `keel::after<keel::all<I>>` orders after every provider built, possibly none, and gives
  no access.
- `keel::all<keel::optional<I>>` is `InvalidDependency`; write `keel::optional<keel::all<I>>`.

## Classes you can't change

A class from a library, or one that must not depend on keel, can be a component without
nested aliases. Declare its dependencies from outside, by specializing the trait
`keel::dependencies<C>` so that it derives from `keel::uses<...>`. keel then constructs it
from the entries' values, as **plain constructor parameters**, in order (`T&`, `T*` for
`optional<T>`, `std::span<I* const>` for `all<I>`):

```cpp
namespace vendor {
class Metrics {  // knows nothing about keel
public:
    explicit Metrics(Logger& log);
};
}  // namespace vendor

template <>
struct keel::dependencies<vendor::Metrics> : keel::uses<Logger> {};
```

The traits `keel::ordering<C>`, `keel::provides<C>` and `keel::lifecycle<C>` work the same
way, deriving from `keel::after<...>`, `keel::implements<...>` and `keel::stages<...>`. A
nested alias, when the class has one, wins over the trait.

The check is looser than for a class that takes `dependencies`. keel can only ask whether
the class is constructible from those values, and C++20 can't see the parameters' exact
types: a `Metrics(Logger log)` that copies the logger compiles too. A class written for
keel takes `dependencies` instead, which can't be mistaken.

When a library class takes plain values rather than components (an endpoint string, a
timeout), subclass it and add the constructor that reads them from your components: see
[Patterns](patterns.md#vendor-classes).
