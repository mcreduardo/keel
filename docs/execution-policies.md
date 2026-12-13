# Execution policies

[keel](../README.md) › docs › Execution policies

Where constructors, stages and destructors run is a decision for the whole application,
not for one component. It is the app's third template argument:

```cpp
using Server = keel::app<Parts>;  // keel::sequential
using Robot = keel::app<RobotParts, keel::stages<keel::start_stop>, keel::own_thread<LidarDriver>>;
using DataLogger = keel::app<LoggerParts, keel::stages<keel::start_stop>, keel::parallel>;
```

| Policy | Constructors and `up` | `down` and destructors |
|---|---|---|
| `keel::sequential` (default) | the calling thread, in construction order | the calling thread, in reverse |
| `keel::own_thread<C...>` | each listed component on a thread of its own; the others on the calling thread | the same: a listed component's whole life is on its thread |
| `keel::parallel` | independent components at the same time, on a pool of threads | the calling thread, in reverse |

The components don't change between policies, and neither do the
[guarantees](lifecycle.md#guarantees): every policy keeps dependency order, constructs
everything before any stage comes up, and destroys nothing before every stage is down.

## `keel::sequential`

**Everything runs on one thread**: the thread that constructs the app, calls `run` and
destroys it, usually the main thread. Components are constructed one after another, in
construction order. That is predictable, and it is what windows, GPU contexts and many SDKs
require. keel creates no thread.

## `keel::own_thread<C...>`

A component whose constructor is slow (a serial device spinning up, a modem registering on
the network) or that must stay on one thread (a GUI toolkit, a thread-bound SDK context)
gets **a thread of its own, from before its constructor until after its destructor**. Its
constructor, its `up` and `down` for every stage, and its destructor all run there, one at
a time. The components not listed run on the calling thread.

```cpp
// The serial lidar takes seconds to spin up: it alone gets a thread of its own.
using Robot = keel::app<RobotParts, keel::stages<keel::start_stop>, keel::own_thread<LidarDriver>>;
```

- Each listed type must be a component of the composition (`OwnThreadNotComposed<C>`). It
  may be an option of a choice; its thread exists only if it is built.
- While a listed component works on its thread, the calling thread goes on with the
  components that don't depend on it, in construction order, and blocks only when nothing
  else is ready.
- Thread affinity is kept: anything the component makes thread-local in its constructor
  (an OpenGL context, a thread-bound handle) is still there in its stages and destructor.

## `keel::parallel`

**Independent components at the same time.** Constructors, and the `up` of each stage, run
on a pool of threads: the calling thread plus helpers, one per component beyond the first,
up to the hardware's thread count. A component starts as soon as everything it is ordered
after has finished. The helpers live for one phase (construction, or one stage's `up`)
and are joined before the next.

```cpp
// The modem's registration and the SSD's file system check overlap.
using DataLogger = keel::app<LoggerParts, keel::stages<keel::start_stop>, keel::parallel>;
```

**`down` and destructors run on the calling thread, in reverse order.** Shutdown is
sequential and predictable.

A component may be constructed on one thread and destroyed on another. A thread-affine
component doesn't belong in a `parallel` app: use `keel::own_thread<...>` for it instead.

## What threads require of you

keel orders the steps: a component never runs before the components it is ordered after
have finished, and everything their constructors and stages did is visible to it (a
dependency's step *happens before* its dependents'). **The thread safety of the components'
own code is yours**, as with `std::thread`. With `own_thread` or `parallel`, any two
components with no dependency path between them may run at the same time, *components on
the calling thread included*. So:

- **Shared dependencies must be thread-safe.** A `Logger` or a metrics registry that
  unrelated components use from their constructors can be called from two threads at
  once. So can any other state they share (globals, singletons in libraries).
- **Order between unrelated components isn't fixed.** Components with no dependency path
  between them may run in a different order than with `sequential`. The calling thread
  still takes its own steps in construction order. `init_order()` stays the dependency
  order; `timings()` shows the order in which the steps finished.
- **A stage's `up` must return.** For work that runs until shutdown, start your own thread
  in `start()` and join it in `stop()`
  ([Patterns](patterns.md#work-that-runs-until-shutdown)). Joining there also keeps that
  thread's use of your dependencies safe: `stop()` runs before any of them is stopped or
  destroyed.

## Failures

If a constructor or an `up` throws:

- nothing new starts, and the steps already running finish;
- everything constructed (or brought up in that stage) is rolled back in reverse order
  (see [Lifecycle](lifecycle.md#failures-during-startup));
- the exception of the **earliest failed component in construction order** is rethrown. The
  others are dropped; each failure is in `timings()` with `failed` set. Which components get
  to fail depends on timing.

A thread for an `own_thread` component that can't be created counts as a failure of that
component's constructor (`std::system_error`). A helper of `parallel` that can't be created
isn't an error: the other threads take its work.

## Debugging: `keel::disable_async_for_debugging`

```cpp
Robot robot(keel::disable_async_for_debugging, args);  // everything on this thread, in construction order
```

Passed as the first argument of the app's constructor, before the externals, it runs every
step of every component on the calling thread, in construction order, as with
`keel::sequential`: to debug, to reproduce a run, or to narrow down a race. `keel::run`
accepts it too, before the externals: `keel::run<Robot>(fn, keel::disable_async_for_debugging, args)`.

## Threads and linking

`own_thread` creates one thread per listed component, for its whole life. `parallel`
creates helpers per phase. Thread names, stack sizes and affinity are not configurable.

The CMake target `keel::keel` links `Threads::Threads`. Without CMake, on Linux, compile and
link with `-pthread`. An app with the `sequential` policy never creates a thread.
