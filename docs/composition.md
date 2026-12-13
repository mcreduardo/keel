# Composing an application

[keel](../README.md) › docs › Composing an application

## `keel::composition<...>` and `keel::app<...>`

```cpp
using Parts = keel::composition<keel::external<CliArgs>, HttpServer, Router, Database, Logger, Config>;
using Server = keel::app<Parts>;                                    // stages<start_stop>, sequential
using Robot = keel::app<RobotParts, keel::stages<Home, keel::start_stop>, keel::own_thread<LidarDriver>>;
```

A **composition** is the list of the application's parts: components,
[bundles](#grouping-keelbundle), [externals](#objects-from-main-keelexternalt),
and for decisions at runtime, [`keel::boot<...>` and choices](runtime-decisions.md). It is
a type and nothing else: it constructs nothing.

An **app** is a composition with a [lifecycle](lifecycle.md) (the stages, in order;
`keel::stages<keel::start_stop>` by default) and an
[execution policy](execution-policies.md) (`keel::sequential` by default):

```cpp
Server server(args);                    // constructs every component, in dependency order
return server.run(&HttpServer::serve);  // brings every stage up, calls serve(), brings them down
                                        // the destructor destroys the components in reverse
```

The composition is checked when the app type is instantiated: types that aren't
components, duplicates, constructors that don't match their declarations, missing and
ambiguous dependencies, cycles, stages, and the rest of
[the compile-time checks](errors.md#at-compile-time). Then keel derives the order from the
dependency graph:

- **Each component comes after everything it depends on**: required dependencies,
  `optional<T>` and `after<T>` when `T` is composed, every provider of an `all<I>` (or
  `optional<all<I>>`, `after<all<I>>`), including every option that may provide it.
  Externals and `keel::boot<...>` come first.
- **Ties are broken by the list.** The earliest listed component that is ready
  (everything it depends on is placed) goes next. That isn't the order of the list:
  in `composition<A, B, C>` where `A` uses `C`, the order is `B C A`. The order is fully
  determined by the graph and the list, and the same on every run.

Construction follows the order; each stage comes up in it; stages go down and components
are destroyed in reverse.

- **Components are stored inside the app object**, not heap-allocated (keel's own tables
  aside).
- **The app can't be copied or moved**: components hold references to each other. Create
  it where it lives, usually in `main()`. To construct it later than where it is declared,
  use `std::optional<App>` and `emplace(...)`.
- **The composition is fixed at compile time.** Configuration can choose between options
  ([Decisions at runtime](runtime-decisions.md)), but it can't add components.
- **One instance per type.** A type is listed once. For several instances of one class, see
  [Patterns](patterns.md#several-instances-of-the-same-class).

## Objects from `main()`: `keel::external<T>`

keel constructs components from their dependencies only. What only `main()` has (`argc`
and `argv`, a settings struct parsed before the app exists, a handle from a host program)
goes in as an **external**: an object the caller owns, listed as `keel::external<T>` and
passed to the app's constructor by reference.

```cpp
struct CliArgs {
    int argc;
    char** argv;
};

class Logger {
public:
    using dependencies = keel::uses<CliArgs>;  // an external is used like any component
    explicit Logger(dependencies d);           // reads --log-level
};

using App = keel::app<keel::composition<keel::external<CliArgs>, Logger>>;

int main(int argc, char** argv) {
    CliArgs args{argc, argv};
    App app(args);  // by reference: args must outlive app
    return app.run([] { return 0; });
}
```

- The app's constructor takes **exactly the composition's externals, in the order
  listed**, as non-const lvalues. Anything else is
  `ExternalsMismatch<TypeList<Expected...>, TypeList<Given...>>`.
- An external is a root of the graph: components may depend on it (`T`, `optional<T>`),
  and a choice's `choose()` may read it. keel never constructs, stages or destroys it.
- `keel::external<T>` goes in the composition's list, or in a bundle listed there (bundles
  are flattened); not in `keel::boot<...>` or a choice's option.
- `keel::disable_async_for_debugging` goes before the externals:
  `App app(keel::disable_async_for_debugging, args);` (see
  [Execution policies](execution-policies.md#debugging-keeldisable_async_for_debugging)).

A component that needs part of a settings struct takes the struct as a dependency and
copies its part in the constructor:

```cpp
struct Settings {
    struct Http {
        int port = 8080;
    } http;
    struct Database {
        std::string url = "postgres://localhost/app";
        int poolSize = 4;
    } database;
};

class Database {
public:
    using dependencies = keel::uses<Settings>;
    explicit Database(dependencies d) : settings_(d.get<Settings>().database) {}

private:
    Settings::Database settings_;
};

class HttpServer {
public:
    using dependencies = keel::uses<Settings, Database>;
    explicit HttpServer(dependencies d) : settings_(d.get<Settings>().http) {}

private:
    Settings::Http settings_;  // a copy
};

int main(int argc, char** argv) {
    Settings settings = parseSettings(argc, argv);
    keel::app<keel::composition<keel::external<Settings>, HttpServer, Database>> app(settings);
    app.run(waitForShutdownSignal);
}
```

## Accessing components from the root

`app.get<T>()` returns a component, an external, or the one provider of an interface;
`app.find<T>()` returns a pointer, `nullptr` if it isn't built:

```cpp
app.get<HttpServer>();   // a component of the app
app.get<Storage>();      // the one component that provides Storage
app.find<Telemetry>();   // nullptr if its option wasn't picked
```

- Both work as soon as the app is constructed, so the root can configure a component
  before `run()`.
- In an app with [choices](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building),
  `get<T>()` of a component in an option that wasn't picked throws `keel::error`; `find<T>()`
  returns `nullptr`.
- A type the app doesn't have is a compile error (`NotInApp<T>`), and so is an interface
  with two providers that can exist together (`AmbiguousInterface<I, TypeList<...>>`).

## Grouping: `keel::bundle<...>`

Name groups of components and reuse them:

```cpp
using Core = keel::bundle<Config, Logger>;
using Persistence = keel::bundle<Database, Migrations, Cache>;
using Http = keel::bundle<Router, HttpServer>;

using Server = keel::app<keel::composition<keel::external<CliArgs>, Core, Persistence, Http>>;
```

- A bundle is **expanded in place**, so `composition<Core, Http>` has the components
  `Config, Logger, Router, HttpServer`. Bundles may contain bundles and choices.
- **Each component and each bundle once.** A component that two bundles contain is
  `DuplicateComponent<T>`; a bundle reached twice is `DuplicateBundle<B>`. Write
  overlapping groups as a shared bundle plus the rest.
- **A bundle is not a dependency.** `keel::uses<Core>` is `InvalidDependency`: a component
  lists the components it uses, each on its own.
- `keel::composition<Core, Router>` and `keel::composition<Config, Logger, Router>` have the
  same components but are different types.

## Composition guards: `require_valid` and `is_valid`

```cpp
static_assert(keel::require_valid<keel::composition<Core, Persistence, Http>>);   // production
static_assert(keel::require_valid<keel::composition<Core, FakeDatabase, Http>>);  // the test variant
static_assert(!keel::is_valid<keel::composition<Core, Http>>);                    // Router needs a Database
```

`require_valid<Composition, Lifecycle>` is true or the compile error the app would give.
`is_valid<Composition, Lifecycle>` is a plain `bool`. The lifecycle defaults to
`keel::stages<keel::start_stop>`; pass the app's own if it has other stages. Put guards
next to the compositions, and every variant is checked on every build, including variants
that no binary of the current build uses. More in
[Inspecting and testing](inspection-and-testing.md#checking-compositions-require_valid-and-is_valid).

## Several compositions in one program

Build variants (production, simulator, test) are different compositions of mostly the same
components, chosen in the composition root:

```cpp
using Device = keel::app<keel::composition<keel::external<CliArgs>, Core, SerialBus, Sensors, Recorder>>;
using Bench = keel::app<keel::composition<keel::external<CliArgs>, Core, SimulatedBus, Sensors, Recorder>>;

int main(int argc, char** argv) {
    CliArgs args{argc, argv};
    return simulate(args) ? keel::run<Bench>(&Recorder::record, args)
                          : keel::run<Device>(&Recorder::record, args);
}
```

`keel::run<AppType>(fn, externals...)` constructs the app from the externals, calls
`run(fn)` on it ([Lifecycle](lifecycle.md#running-the-app)) and returns what `fn` returns,
by value. Each composition is checked on its own, and only the ones you instantiate (or
guard) are checked.

A command-line tool with subcommands works the same way. Each subcommand gets its own
composition, so `tool status` doesn't pay for an HTTPS client it never uses:

```cpp
using StatusApp = keel::app<keel::composition<keel::external<CliArgs>, Core, LocalCache, StatusCommand>>;
using SyncApp = keel::app<keel::composition<keel::external<CliArgs>, Core, LocalCache, HttpClient, SyncCommand>>;

if (command == "status") return keel::run<StatusApp>(&StatusCommand::execute, args);
if (command == "sync") return keel::run<SyncApp>(&SyncCommand::execute, args);
```

A separate composition is also how you leave a feature out of the binary. To switch it off
by configuration instead, see [Decisions at runtime](runtime-decisions.md).

## The composition as data

`Composition::result()` returns the graph as a `constexpr keel::graph<N, E>`: the nodes in
construction order (name, boot, external, the choice it is an option of) and the edges
(from, to, kind). A tool or a test can check the architecture without an app, at compile
time. See [Inspecting and testing](inspection-and-testing.md#the-composition-as-data).

## Large compositions

The construction order is computed at compile time, in O(n²) for n components. An app of
300 components compiles and runs within the default limits of GCC and of Clang 17 or newer,
including `Composition::result()`, `to_dot()` and a `keel::all<I>` of 300 providers (keel's
tests compose 300). Older Clang needs `-fconstexpr-steps=10000000` at that size. MSVC's default
constexpr step limit is about ten times lower: compositions of around a hundred components or
more need `/constexpr:steps10000000` (keel's own tests set both).
