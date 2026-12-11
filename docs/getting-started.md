# Getting started

[keel](../README.md) › docs › Getting started

## Installation

keel is one header, `keel.hpp`. It needs C++20 and nothing besides the standard library.

**With CMake**, add the repository as a subdirectory (or fetch it) and link the target:

```cmake
add_subdirectory(keel)  # or FetchContent_Declare(keel GIT_REPOSITORY https://github.com/mcreduardo/keel.git GIT_TAG main)
target_link_libraries(app PRIVATE keel::keel)
```

`keel::keel` carries the include path, C++20 and the threads library.

**Without CMake**, copy `keel.hpp` into your project and include it:

```sh
c++ -std=c++20 -I path/to/keel main.cpp -o app            # macOS
g++ -std=c++20 -I path/to/keel main.cpp -o app -pthread   # Linux: -pthread is needed
```

keel runs components on threads of their own when they ask for it
([async startup](async.md)), so on Linux it needs `-pthread`.

## A complete program

Three components: `Config` reads the command line, `Logger` uses `Config`, and `Greeter`
uses both.

```cpp
#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <string>

// A component with no dependencies. It receives argc/argv in its constructor.
class Config : public keel::Component<> {
public:
    Config(int argc, char** argv) : name_(argc > 1 ? argv[1] : "world") {}
    const std::string& name() const { return name_; }

private:
    std::string name_;
};

// Logger uses Config: listed in its base class.
class Logger : public keel::Component<Config> {
public:
    Logger() { info("logger ready"); }
    ~Logger() { info("logger closing"); }
    void info(const std::string& message) const { std::printf("[info] %s\n", message.c_str()); }
};

// Greeter uses Config and Logger.
class Greeter : public keel::Component<Config, Logger> {
public:
    int greet() {
        logger_.info("hello, " + config_.name());
        return 0;
    }

private:
    // Dependencies are constructed before Greeter. Fetch them once and keep them.
    const Config& config_ = getComponent<Config>();
    const Logger& logger_ = getComponent<Logger>();
};

// The composition: every component of the application, in any order.
using HelloApp = keel::App<Greeter, Logger, Config>;

int main(int argc, char** argv) try {
    // Construct, start, call Greeter::greet, stop, destroy.
    return keel::run<HelloApp>(&Greeter::greet, argc, argv);
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
```

```sh
$ c++ -std=c++20 -I path/to/keel hello.cpp -o hello && ./hello Ada
[info] logger ready
[info] hello, Ada
[info] logger closing
```

Things to notice:

- **The order in the list doesn't matter.** `Greeter` comes first in `App<Greeter, Logger,
  Config>`, but keel constructs `Config`, then `Logger`, then `Greeter`, and destroys
  them in reverse.
- **Undeclared dependencies don't compile.** If `Greeter` called `getComponent<Database>()`
  without listing `Database`, that line would be a compile error.
- **Missing components don't compile.** Remove `Logger` from the list and the error is
  `MissingDependency<Greeter, Logger>`.
- **The constructor initializes, the destructor releases.** A component's dependencies
  are usable in both: `Logger` still exists when `Greeter` is destroyed.
- **Destructors are `noexcept`**, and so is `stop()`. Shutdown has nobody to report a
  failure to; a `stop()` override without `noexcept`, or a destructor declared
  `noexcept(false)`, doesn't compile.

## Components

A **component** is an object that:

- **lives as long as the application**: created once at startup, destroyed at shutdown;
- **owns some state or resource**: a file, a socket, threads, a device handle, parsed
  configuration;
- **has a [lifecycle](lifecycle.md)**: constructor, `start()`, `stop()`, destructor;
- **exists once per application.** There is one `Logger`, not many. (For several
  instances of one class, see [Patterns](patterns.md#several-instances-of-the-same-class).)

Good components: command-line arguments, configuration, logger, database pool, cache, HTTP
server, worker pool, device manager, metrics exporter.

Not components: value types, algorithms, per-request objects, small helpers. Those live
*inside* components.

A class becomes a component by deriving from `keel::Component<...>`, which lists its
dependencies:

```cpp
class Clock : public keel::Component<> { /* ... */ };                    // uses nothing
class Logger : public keel::Component<Config> { /* ... */ };             // uses Config
class Exporter : public keel::Component<Aggregator, Logger> { /* ... */ };
```

The listed types may be **forward-declared** in the header. Their definitions are needed
where you call `getComponent<T>()` (typically the `.cpp`) and where the application is
composed:

```cpp
// exporter.hpp
#include "keel.hpp"

class Aggregator;
class Logger;

class Exporter : public keel::Component<Aggregator, Logger> {
public:
    Exporter();  // defined in exporter.cpp, which includes aggregator.hpp and logger.hpp
};
```

## Getting a dependency

Inside a component, `getComponent<T>()` returns a `T&`. It compiles **only if `T` is in the
component's list**:

```cpp
class Exporter : public keel::Component<Aggregator, Logger> {
    Aggregator& aggregator_ = getComponent<Aggregator>();  // OK
    Logger& logger_ = getComponent<Logger>();              // OK
    Database& database_ = getComponent<Database>();        // compile error: Database isn't listed
};
```

```
error: static assertion failed due to requirement 'detail::contains<Database, keel::detail::TypeList<Aggregator, Logger>>':
keel: getComponent<T>() requires T to be listed in this component's keel::Component<...>
```

Rules:

- **Dependencies are usable from the constructor to the destructor**, member initializers
  included. keel constructs each component after its dependencies, and destroys it before
  them.
- **Fetch once, keep the reference.** A lookup is a hash-map access plus lifecycle checks
  (it doesn't allocate), so it isn't meant for a hot path. Resolve dependencies in the
  constructor or a member initializer and store them.
- `getComponent` is `protected`. Code outside the component can't use it to reach into
  other components.

Dependencies can also be optional, ordering-only, on an interface, or on a list of
providers: see [Dependencies and interfaces](dependencies.md).

## The composition root

The **composition root** is the one place that lists the application's components,
usually `main()`:

```cpp
auto app = keel::compose<HttpServer, Router, Database, Cache, Logger, Config>(argc, argv);
```

keel checks the composition **at compile time**: one error per mistake, at each place that
needs it, naming the types. In the requirement text, `<X, Y>` names the types
(`MissingDependency<Router, Database>`: Router needs Database), and the last note is the
line of your code that composed the App.

| Check | What fails | Error |
|---|---|---|
| Every required dependency is composed | `Router` uses `Database`, which isn't listed | `MissingDependency<Router, Database>` |
| No cycles | `A` uses `B`, `B` uses `A` | `DependencyCycle<TypeList<A, B>>` |
| Each component once | `Logger` listed twice | `DuplicateComponent<Logger>` |
| A dependency on one interface has one provider | two components provide `Cache`, and someone needs one `Cache` | `AmbiguousDependency<...>` |
| `All<I>` has a provider | a component lists `All<Sensor>`, no sensor is composed | `MissingProvider<Fusion, Sensor>` |

[Errors](errors.md) has every check, with an example and the fix for each.

Then keel computes the **init order**, the order of construction, from the dependency graph. The order of the list only
breaks ties between components that don't depend on each other. More in
[Composing an application](composition.md).

## Mistakes the compiler can't catch

A few mistakes compile and do nothing, because a hook with the wrong signature is just
another member function:

- `void start(int)`, or an `init()` left over from keel 0.2, is never called. With `override` it is a compile
  error instead. **Write `override` on every hook**, and let the compiler
  remind you: `-Wsuggest-override` (Clang and GCC) warns about a hook written without it,
  and Clang's `-Winconsistent-missing-override` about a class that uses it on some hooks
  only.
- A constructor that takes only some of `compose()`'s arguments is skipped, and the
  component is default-constructed ([Constructor arguments](composition.md#constructor-arguments)).

## Where next

- [A whole application](walkthrough.md): one program that uses the main features.

- [Dependencies and interfaces](dependencies.md): every kind of dependency.
- [Lifecycle](lifecycle.md): what runs when, and what happens when startup fails.
- [Decisions at runtime](runtime-decisions.md): switching components by configuration.
- [Patterns](patterns.md): recipes for common situations.
- The [examples](../examples/) are small programs that build and run.
