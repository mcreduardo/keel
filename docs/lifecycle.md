# Lifecycle

[keel](../README.md) › docs › Lifecycle

## Constructor, start, stop, destructor

A component initializes in its constructor and releases in its destructor, like any C++
object. Its dependencies are usable in both, member initializers included. Two optional
hooks, protected virtual functions of keel's component base class, cover activity. Override
them if you need them; they can be private in your class. Mark them `override`: without it,
a hook with a different signature compiles and is never called.

```cpp
class HttpServer : public keel::Component<Router, Config, Logger> {
public:
    HttpServer();                     // acquire and configure: bind the socket, read settings
    ~HttpServer();                    // release: close the socket

private:
    void start() override;            // begin activity: accept connections, start threads
    void stop() noexcept override;    // end activity: stop accepting, drain requests

    Logger& log_ = getComponent<Logger>();
};
```

The application runs them in this order:

```
construct each component  (dependency order: the App's constructor)
start() of each component (dependency order, after every component is constructed)
          ... the application runs ...
stop()  of each component (reverse order)
destroy each component    (reverse order: the App's destructor)
```

Why two pairs? Construction and destruction are about **resources**, `start`/`stop` about
**activity**. A web server opens its socket in its constructor but accepts connections only
in `start()`, once everything else is ready. On shutdown it stops accepting before the
database it uses is stopped. Most components need only a constructor, and maybe a
destructor.

**`stop()` and the destructor are `noexcept`**: shutdown has nobody to report a failure to.
A `stop()` override without `noexcept` doesn't compile, nor does a component whose
destructor is `noexcept(false)`. An exception that escapes either ends the program
(`std::terminate`). Handle or log cleanup failures inside.

In an App with [choices](runtime-decisions.md#keelboot-and-keelchoice-decide-before-building),
the App's constructor first constructs `keel::Boot<...>`, then makes the choices, then
constructs the rest. An option that isn't picked is never constructed.

## Guarantees

- **When your constructor runs,** every component you depend on is constructed.
- **When your `start()` runs,** *every* component in the application is constructed, and
  every component you depend on has finished `start()`.
- **When your `stop()` runs,** every component that depends on you has already stopped.
- **When your destructor runs,** every component has stopped, every component that depends
  on you is destroyed, and your dependencies still exist: you can still use them (log
  "closing").

"Depend on" covers required dependencies, `Optional<T>` and `After<T>` when `T` is
composed, and every provider of an `All<I>` (or `Optional<All<I>>`, `After<All<I>>`), of
those built. Components with no dependency path between them keep the order of the
`compose<...>` list, but don't rely on that: if the order matters, declare it (`After<T>` if
there is no real use).

These guarantees also hold when components are constructed or started on threads of their
own: see [Async startup](async.md).

## Using dependencies

`getComponent`, `findComponent` and `getAll` work from the constructor (member initializers
included) to the destructor. Keep the references as members:

```cpp
class Database : public keel::Component<Config, Logger> {
    Config& config_ = getComponent<Config>();
    Logger& log_ = getComponent<Logger>();
    // ...
};
```

**Virtual calls in a constructor** reach the class being constructed, not a subclass (plain
C++). A component that is subclassed and needs something from the subclass takes it as a
constructor parameter.

A component's own threads (started in `start()`) may use them until `stop()` joins those
threads. A component constructed outside an App (in a unit test, say) can be constructed,
but its lookups throw `keel::Error`; test it in an App with fakes instead (see
[Inspection and testing](inspection-and-testing.md)).

**Callbacks into a dependent.** If a component hands a callback to one of its dependencies
(often how a cycle is broken), register it in the constructor or `start()` and unregister it
in `stop()` or the destructor. The dependency outlives you, so unregistering is always
possible, and the dependency never calls into a destroyed component. A subscription object
that unregisters in its destructor does this for you (see [Patterns](patterns.md#callbacks-into-a-dependent)).

## Failures during startup

Throw from a constructor or from `start()` to abort startup. keel then rolls back:

- **A constructor threw:** keel destroys the components already constructed, in reverse
  order, and the exception leaves the App's constructor **unchanged**. The component that
  threw isn't destroyed (it was never constructed); its members are, as C++ does for any
  throwing constructor.
- **A `start()` threw:** keel stops the components already started, in reverse order, and
  rethrows **unchanged**. The component that threw gets no `stop()`. Every component is still
  constructed; the App's destructor destroys them.

```cpp
Database::Database() {
    if (!connect(config_.url())) throw std::runtime_error("cannot connect to " + config_.url());
}
```

```cpp
try {
    keel::run<ServerApp>(serve, argc, argv);
} catch (const std::exception& e) {
    std::fprintf(stderr, "startup failed: %s\n", e.what());  // "cannot connect to ..."
    return 1;
}
```

After a failed `start()` the App can't be started again (`start()` throws `keel::Error`),
and `stop()` does nothing. `examples/lifecycle.cpp --fail` shows a rollback.

## Driving the lifecycle

Constructing the App initializes it; destroying it releases everything.

**The short way: `run`.** It does `start()`, your code and `stop()`, and stops even if your
code throws. It returns what your code returns:

```cpp
using ServerApp = keel::App<HttpServer, Router, Database, Logger, Config>;
ServerApp app(argc, argv);  // constructs every component

app.run([] { waitForShutdownSignal(); });                                  // a callable with no arguments
app.run([](ServerApp& running) { running.getComponent<Router>(); });       // or one that takes the App
app.run(&HttpServer::serveForever);                                        // or a component's member function
```

(Each line shows one form; an `App` runs once. `waitForShutdownSignal` is defined in
[Patterns](patterns.md#running-until-sigint-or-sigterm).)

- `stop()` runs **after `fn` returns** (or throws). A service's `fn` waits for the shutdown
  signal; the components work on their own threads meanwhile. The components are destroyed
  with the App.
- `run(&C::f)` calls `f` on the component `C`, or on the one component that provides the
  interface `C`. `f` must be accessible where you write `&C::f` (public, for `main()`). It
  resolves `C` before `start()`.
- A member function inherited from a base class has the base's type (`&Server::serve` may
  be a `void (Loop::*)()`), so it works only if the component provides `Loop`; otherwise
  use a lambda.
- A callable that accepts both no arguments and the App gets the App. Name the App type
  (`using ServerApp = ...`) to write the parameter without templates.
- `return app.run(&Cli::execute);` works as an exit code.
- `keel::run<AppType>(fn, args...)` constructs the App from `args`, runs it and destroys it
  in one call (see [Composing an application](composition.md#several-compositions-in-one-program)).
  It returns by value; a reference returned by `fn` would refer to a destroyed component.

**The explicit way:**

```cpp
ServerApp app(argc, argv);
app.start();
waitForShutdownSignal();  // see Patterns
app.stop();               // the destructor does it too
```

- `start()` runs once per App. Calling it again (also after `stop()`), or `run()` after
  `start()`, throws `keel::Error`. There is no restart: create a new App.
- `stop()` does nothing unless the app is started, and nothing the second time. It is
  `noexcept`.
- To construct the App later than where it is declared, use `std::optional<ServerApp>` and
  `emplace(...)`.
