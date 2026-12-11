# Async startup

[keel](../README.md) › docs › Async startup

## Single-threaded by default

**By default, everything runs on one thread**: the thread that constructs the App and
calls `start()` and `stop()` on it, usually the main thread. Components are constructed one
after another, in init order. That is predictable, and it is what windows, GPU contexts
and many SDKs require.

## Opting in: `keel::AsyncInit` and `keel::AsyncStart`

A component whose constructor or `start()` is slow (connecting to a database, warming a cache,
joining multicast groups, loading a model) can run it **on a thread of its own**, by
deriving from one of these base classes:

```cpp
class Database : public keel::Component<Config, Logger>, public keel::AsyncInit {
public:
    Database();  // connects: runs on its own thread
};

class FeedHandler : public keel::Component<Config>, public keel::AsyncStart {
    void start() override;  // joins multicast groups: runs on its own thread
};
```

| Base class | Effect |
|---|---|
| `keel::AsyncInit` | its constructor runs on a thread of its own |
| `keel::AsyncStart` | `start()` runs on a thread of its own |

Derive from it publicly, once (privately or twice is `InaccessibleBase`); a subclass of
an async component is async too. It is not a dependency: listing it in
`keel::Component<...>`, alone or inside another entry, is `InvalidDependency`, and it
doesn't go in `compose<...>`.

## How the scheduling works

- **An async component waits on its own thread.** Each one gets a thread when the phase
  (construction or start) begins, and runs as soon as every component it is ordered after has finished. A chain
  of async components never waits for the calling thread.
- **The calling thread doesn't wait if it has other work.** It goes through the other
  components in init order. It skips those still waiting for an async component and comes
  back to them later. It blocks only when nothing is ready.
- **It runs first what an async component waits for.** Among the ready components, it
  picks one that some async component waits for (directly or through others), so nothing
  unrelated delays the slow one.
- **Dependency order always holds.** A component, async or not, never runs before the
  components it is ordered after have finished, and everything their constructors and
  hooks did is visible to it.
- **`start()` begins only after every component is constructed**, async ones included.
- **`stop()` and destruction always run on the calling thread**, in reverse order.
- The App's constructor and `start()` return only when every thread has finished.

So components with no dependency path between them may run in a different order than
without async. For the same reason, a component that calls `App::getComponent<T>()` on the App
itself (rather than its own `getComponent`) gets an answer that depends on timing, for any
`T` it isn't ordered after. `App::initOrder()` stays the dependency order; `App::timings()` shows the
order in which the calls finished.

From `examples/async.cpp`: `Database` and `Cache` take about 100 ms each and are
`AsyncInit`. The main thread constructs `AuditLog` meanwhile and comes back for `Metrics`
and `HttpServer` once their async dependencies are done:

```
init   Config     (main thread)
init   AuditLog   (main thread)    <- while Database and Cache connect
init   Cache      (async thread)
init   Database   (async thread)
init   Metrics    (main thread)    <- after Database: came back for it
init   HttpServer (main thread)
```

## What async requires of you

**Async is a property of the whole application, not of one component.** Once any
component is async, any two components with no dependency path between them may run at the
same time, *synchronous ones included*. So:

- **Shared dependencies must be thread-safe.** A `Logger` or a metrics registry that
  unrelated components use from their constructors can be called from two threads at once.
  So can any other state they share (globals, singletons in libraries).
- **Thread affinity.** An async constructor or `start()` runs on a worker thread, while
  `stop()` and the destructor run on the thread that drives the App. Don't rely on
  `thread_local` state, thread-bound contexts (OpenGL, CUDA, some SDKs), or locks held
  from the constructor to the destructor.
- **`start()` must return.** An `AsyncStart` component's thread ends when `start()` returns,
  and `App::start()` waits for it. For work that runs until shutdown, start your own thread
  in `start()` and join it in `stop()`. Joining there also keeps that thread's lookups
  safe: `stop()` runs before any of your dependencies is stopped or destroyed.

## Failures

If a constructor or `start()` throws:

- nothing new starts, and the calls already running finish;
- everything constructed (or started) is rolled back in reverse order, on the calling
  thread (see [Lifecycle](lifecycle.md#failures-during-startup));
- the exception of the **earliest failed component in init order** is rethrown. The others
  are dropped; each failure is in `App::timings()` with `failed` set. Which components get
  to fail depends on timing.

A thread that can't be created counts as a failure of its component
(`std::system_error`).

## Debugging: `keel::disableAsyncForDebugging`

```cpp
ServerApp app(keel::disableAsyncForDebugging, argc, argv);  // everything on this thread, in init order
```

Passed as the first argument of the App's constructor (or of `compose`, or after `fn` in
`keel::run<AppType>(fn, ...)`), it runs every component on the calling thread, as if none
derived from `AsyncInit` or `AsyncStart`: to debug, to reproduce a run, or to narrow down a
race. It isn't passed on to the components.

## Threads and linking

keel creates one thread per async component and phase, when the phase begins (no pool).
Thread names, stack sizes and affinity are not configurable.

The CMake target `keel::keel` links `Threads::Threads`. Without CMake, on Linux, compile and
link with `-pthread`. An application without async components never creates a thread.
