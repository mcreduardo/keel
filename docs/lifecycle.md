# Lifecycle

[keel](../README.md) › docs › Lifecycle

## Constructor, stages, destructor

A component initializes in its constructor and releases in its destructor, like any C++
object. Its dependencies are usable in both. Between the two, a component may take part in
**stages**: steps that come up once every component is constructed and go down before any
is destroyed. The usual one is `keel::start_stop`, which calls `start()` and `stop()`:

```cpp
class HttpServer {
public:
    using dependencies = keel::uses<Router, Config, Logger>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit HttpServer(dependencies d);  // acquire and configure: bind the socket, read settings
    ~HttpServer();                        // release: close the socket
    void start();                         // begin activity: accept connections, start threads
    void stop() noexcept;                 // end activity: stop accepting, drain requests
};
```

The app runs them in this order:

```
construct each component                 (dependency order: the app's constructor)
for each stage of the app, in order:     (run(fn))
    up: each component in the stage      (dependency order)
fn
for each stage of the app, in reverse:
    down: each component in the stage    (reverse order)
destroy each component                   (reverse order: the app's destructor)
```

Why both? Construction and destruction are about **resources**, stages about **activity**.
A web server opens its socket in its constructor but accepts connections only in
`start()`, once everything else is ready. On shutdown it stops accepting before the
database it uses is stopped. Most components need only a constructor, and maybe a
destructor.

**A stage's down and the destructor are `noexcept`**: shutdown has nobody to report a
failure to. `keel::start_stop` requires `void stop() noexcept` (a `stop()` without
`noexcept` is `CannotDoStage`), and a component whose destructor is `noexcept(false)` is
`ThrowingDestructor`. An exception that escapes either ends the program
(`std::terminate`). Handle or log cleanup failures inside.

In an app with [choices](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building),
the app's constructor first constructs `keel::boot<...>`, then makes the choices, then
constructs the rest. An option that isn't picked is never constructed.

## Taking part in stages

Stages are opt-in. A component takes part in the stages its `lifecycle` lists, and in no
other:

```cpp
using lifecycle = keel::stages<keel::start_stop>;  // start() and stop()
```

- **Each stage the component lists must be one of the app's** (`StageNotInApp`), and the
  component must be able to do it: `Stage::up(c)` and `Stage::down(c)` must compile, and
  `Stage::down(c)` must be `noexcept` (`CannotDoStage`).
- **A class written for keel declares its lifecycle.** If a class declares `dependencies`,
  `ordering` or `provides`, and could do one of the app's stages (it has `start()` and
  `stop()`, say) but has no `lifecycle`, that is `UndeclaredLifecycle`: keel would never
  call those functions. Declare the stages, or `using lifecycle = keel::stages<>;` if the
  functions aren't for keel.
- A class with no keel declarations at all isn't checked: its `start()` is just a member
  function. A class you can't change declares its stages through the trait
  `keel::lifecycle<C>` ([Classes you can't change](dependencies.md#classes-you-cant-change)).

## The app's stages

The app lists its stages, in the order they come up, as its second template argument:

```cpp
using Server = keel::app<Parts>;                                              // keel::stages<keel::start_stop>
using Cell = keel::app<CellParts, keel::stages<Home, keel::start_stop>>;      // home, then start
using Demo = keel::app<DemoParts, keel::stages<>>;                            // constructors and destructors only
```

**Stages come up in the app's order, one stage across all components before the next**:
every component taking part in `Home` homes, then every component taking part in
`start_stop` starts. They go down in reverse: every component stops, then every component
parks. A component may take part in some of the app's stages only.

### Writing a stage

A stage is a type with a `name`, a static `up(c)` and a static `noexcept` `down(c)`:

```cpp
// Homing moves the axes to their reference switches; parking moves them back.
struct Home {
    static constexpr std::string_view name = "home";
    static void up(auto& c) requires requires { c.home(); } { c.home(); }
    static void down(auto& c) noexcept requires requires { c.park(); } { c.park(); }
};

class ArmDriver {
public:
    using dependencies = keel::uses<Fieldbus, SafetyMonitor>;
    using lifecycle = keel::stages<Home, keel::start_stop>;  // homes, then runs the servo loop

    explicit ArmDriver(dependencies d);
    void home();
    void park() noexcept;
    void start();
    void stop() noexcept;
};
```

- The `requires` clauses let keel tell whether a component can do the stage, so a component
  without `home()` gets `CannotDoStage<C, Home>` and not an error deep inside `up`.
- A stage with nothing to undo still has a `down`: `static void down(auto&) noexcept {}`.
- `name` appears in [`timings()`](inspection-and-testing.md#timings).
- A `down` that isn't `noexcept` is `CannotDoStage` for every component taking part.
- The app lists each stage once (`DuplicateStage`) and only stages: a type without `name` is
  `NotAStage`. An app has at most 64 stages (`TooManyStages`).

## Guarantees

- **When your constructor runs,** every component you depend on is constructed.
- **When your `up` runs for a stage S,** *every* component in the application is
  constructed, every earlier stage of the app is up, and every component you depend on has
  finished S's `up`, if it takes part in S. Dependency order holds transitively, through
  components that don't take part in S: if A takes part in S, B doesn't, and C depends on B
  which depends on A, A's `up` finishes before C's begins.
- **When your `down` runs for S,** every component that depends on you has finished S's
  `down`, and every later stage is down.
- **When your destructor runs,** every stage is down for every component, every component
  that depends on you is destroyed, and your dependencies still exist: you can still use
  them (log "closing").

"Depend on" covers required dependencies, `optional<T>` and `after<T>` when `T` is built,
and every provider of an `all<I>` (or `optional<all<I>>`, `after<all<I>>`) of those built.
Between components with no dependency path between them, the order is deterministic: the
earliest listed component that is ready (everything it depends on is done) goes first. That
isn't the order of the list: in `composition<A, B, C>` where `A` uses `C`, the order is
`B C A`. Don't rely on it: if the order matters, declare it (`keel::after<T>` if there is
no real use).

These guarantees hold under every [execution policy](execution-policies.md).

## Using dependencies

The constructor reads the dependencies and keeps them as members:

```cpp
class Database {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit Database(dependencies d) : config_(d.get<Config>()), log_(d.get<Logger>()) {}

private:
    const Config& config_;
    Logger& log_;
};
```

They stay valid until the component is destroyed. **Virtual calls in a constructor** reach
the class being constructed, not a subclass (plain C++). A component that is subclassed and
needs something from the subclass takes it as a constructor parameter.

A component's own threads (started in `start()`) may use its dependencies until `stop()`
joins those threads.

**Callbacks into a dependent.** If a component hands a callback to one of its dependencies
(often how a cycle is broken), register it in the constructor or `start()` and unregister
it in `stop()` or the destructor. The dependency outlives you, so unregistering is always
possible, and the dependency never calls into a destroyed component. A subscription object
that unregisters in its destructor does this for you (see
[Patterns](patterns.md#callbacks-into-a-dependent)).

## Failures during startup

Throw from a constructor or from a stage's `up` to abort startup. keel then rolls back:

- **A constructor threw:** keel destroys the components already constructed, in reverse
  order, and the exception leaves the app's constructor **unchanged**. The component that
  threw isn't destroyed (it was never constructed); its members are, as C++ does for any
  throwing constructor.
- **An `up` threw** (inside `run`): keel brings the components that finished that stage
  down for it, in reverse order, then brings the earlier stages down, and `run` rethrows
  **unchanged**. The component that threw gets no `down` for that stage. Every component is
  still constructed; the app's destructor destroys them. `fn` is never called.

**Strong guarantee per stage:** a stage that fails to come up leaves no component up in it,
so the app is back where it was before the stage began.

```cpp
Database::Database(dependencies d) : config_(d.get<Config>()), log_(d.get<Logger>()) {
    if (!connect(config_.url())) throw std::runtime_error("cannot connect to " + config_.url());
}
```

```cpp
try {
    CliArgs args{argc, argv};
    return keel::run<ServerApp>(serve, args);
} catch (const std::exception& e) {
    std::fprintf(stderr, "startup failed: %s\n", e.what());  // "cannot connect to ..."
    return 1;
}
```

After a failed `run` the app can't run again (`run` throws `keel::error`). Create a new app.
`examples/lifecycle.cpp --fail` shows a rollback.

## Running the app

Constructing the app initializes it; destroying it releases everything. **`run(fn)`** does
the rest: it brings every stage up in order, calls `fn`, and brings every stage down in
reverse, also when `fn` throws. It returns what `fn` returns:

```cpp
using ServerApp = keel::app<keel::composition<HttpServer, Router, Database, Logger, Config>>;
ServerApp app;  // constructs every component

app.run([] { waitForShutdownSignal(); });                      // a callable with no arguments
app.run([](ServerApp& running) { running.get<Router>(); });    // or one that takes the app
app.run(&HttpServer::serveForever);                            // or a component's member function
```

(Each line shows one form: **`run` runs once per app**. `waitForShutdownSignal` is defined
in [Patterns](patterns.md#running-until-sigint-or-sigterm).)

- The stages go down **after `fn` returns** (or throws). A service's `fn` waits for the
  shutdown signal; the components work on their own threads meanwhile. The components are
  destroyed with the app.
- `run(&C::f)` calls `f` on the component `C`, or on the one component that provides the
  interface `C`. `f` must be accessible where you write `&C::f` (public, for `main()`). keel
  resolves `C` before any stage comes up.
- A member function inherited from a base class has the base's type (`&Server::serve` may
  be a `void (Loop::*)()`), so it works only if the component provides `Loop`; otherwise use
  a lambda.
- A callable that accepts both no arguments and the app gets the app. Name the app type
  (`using ServerApp = ...`) to write the parameter without templates.
- `return app.run(&Cli::execute);` works as an exit code.
- Calling `run` a second time, also after a failed one, throws `keel::error`.
- `run(&C::f)` with an `f` that has both a `const` and a non-`const` overload is ambiguous
  and doesn't compile: call it from a lambda, `[&app] { return app.get<C>().f(); }`.
- `keel::run<AppType>(fn, externals...)` constructs the app, runs it and destroys it in one
  call (see [Composing an application](composition.md#several-compositions-in-one-program)).
  It returns by value, and the app is destroyed before it returns: what `fn` returns must
  not refer into a component. That covers references, but also pointers, spans,
  `std::string_view`s and other views. Return a copy (`std::string`, `std::vector`).

**No stage-by-stage API in production.** The app has no `start()` or `stop()`. A program
that must wait between stages puts the wait in a component: an arm that must not home
before the operator confirms asks the operator panel in its `home()`, and throws if the
operator declines. Tests that need one stage at a time use
[`keel::testing::up<S>` and `keel::testing::down<S>`](inspection-and-testing.md#one-stage-at-a-time-keeltesting).
If stages are still up when the app is destroyed, its destructor brings them down first.
