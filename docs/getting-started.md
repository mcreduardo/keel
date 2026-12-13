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

keel can run components on threads ([execution policies](execution-policies.md)), so on
Linux it needs `-pthread`.

## A complete program

Three components: `Config` reads the command line, `Logger` uses `Config`, and `Greeter`
uses both. The command line itself belongs to `main()`: it is an *external*, an object
the caller owns and keel only hands to the components that use it.

```cpp
#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <string>

// The command line, owned by main(): an external, not constructed by keel.
struct CliArgs {
    int argc;
    char** argv;
};

// A component reading the command line.
class Config {
public:
    using dependencies = keel::uses<CliArgs>;

    explicit Config(dependencies d) {
        const CliArgs& args = d.get<CliArgs>();
        name_ = args.argc > 1 ? args.argv[1] : "world";
    }
    const std::string& name() const { return name_; }

private:
    std::string name_;
};

// Logger uses Config.
class Logger {
public:
    using dependencies = keel::uses<Config>;

    explicit Logger(dependencies) { info("logger ready"); }
    ~Logger() { info("logger closing"); }
    void info(const std::string& message) const { std::printf("[info] %s\n", message.c_str()); }
};

// Greeter uses Config and Logger.
class Greeter {
public:
    using dependencies = keel::uses<Config, Logger>;

    // Config and Logger are constructed before Greeter. Keep the references.
    explicit Greeter(dependencies d) : config_(d.get<Config>()), logger_(d.get<Logger>()) {}

    int greet() {
        logger_.info("hello, " + config_.name());
        return 0;
    }

private:
    const Config& config_;
    const Logger& logger_;
};

// The composition: every component of the application, in any order.
using HelloApp = keel::app<keel::composition<keel::external<CliArgs>, Greeter, Logger, Config>>;

int main(int argc, char** argv) try {
    CliArgs args{argc, argv};
    // Construct everything, call Greeter::greet, destroy everything.
    return keel::run<HelloApp>(&Greeter::greet, args);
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

- **No base class.** A component is a plain class. It says what it uses in a nested alias,
  `using dependencies = keel::uses<...>`, and its constructor takes that type as its one
  parameter.
- **The order in the list doesn't matter.** `Greeter` comes first in the composition, but
  keel constructs `Config`, then `Logger`, then `Greeter`, and destroys them in reverse.
- **Undeclared dependencies don't compile.** If `Greeter` called `d.get<Database>()`
  without listing `Database`, that line would be a compile error.
- **Missing components don't compile.** Remove `Logger` from the composition and the error
  is `MissingDependency<Greeter, Logger>`.
- **The constructor initializes, the destructor releases.** A component's dependencies are
  usable in both: `Logger` still exists when `Greeter` is destroyed.
- **Destructors must not throw.** A component whose destructor is `noexcept(false)` doesn't
  compile.

## Components

A **component** is an object that:

- **lives as long as the application**: created once at startup, destroyed at shutdown;
- **owns some state or resource**: a file, a socket, threads, a device handle, parsed
  configuration;
- **exists once per application.** There is one `Logger`, not many. (For several
  instances of one class, see [Patterns](patterns.md#several-instances-of-the-same-class).)

Good components: configuration, logger, database pool, cache, HTTP server, worker pool,
device manager, metrics exporter.

Not components: value types, algorithms, per-request objects, small helpers. Those live
*inside* components.

A class needs nothing from keel to be a component. It can declare four things, each a
nested alias of its own kind:

| Alias | Says | Details |
|---|---|---|
| `using dependencies = keel::uses<...>;` | what it uses; its constructor takes this as its parameter | [Dependencies](dependencies.md) |
| `using ordering = keel::after<...>;` | what it comes after, without using it | [Dependencies](dependencies.md#ordering-only-keelafter) |
| `using provides = keel::implements<...>;` | the interfaces it can be found by | [Interfaces](dependencies.md#interfaces-keelimplements) |
| `using lifecycle = keel::stages<...>;` | the stages it takes part in (`start()`/`stop()`, say) | [Lifecycle](lifecycle.md) |

All four are optional. A class with none of them is default-constructed and destroyed,
nothing else:

```cpp
class Clock { /* ... */ };                                         // uses nothing
class Logger { public: using dependencies = keel::uses<Config>; /* ... */ };
class Exporter { public: using dependencies = keel::uses<Aggregator, Logger>; /* ... */ };
```

The types in `keel::uses<...>` may be **forward-declared** in the header. Their definitions
are needed where the constructor reads them (typically the `.cpp`) and where the
application is composed:

```cpp
// exporter.hpp
#include "keel.hpp"

class Aggregator;
class Logger;

class Exporter {
public:
    using dependencies = keel::uses<Aggregator, Logger>;
    explicit Exporter(dependencies d);  // defined in exporter.cpp

private:
    Aggregator& aggregator_;
    Logger& logger_;
};

// exporter.cpp, which includes aggregator.hpp and logger.hpp
Exporter::Exporter(dependencies d) : aggregator_(d.get<Aggregator>()), logger_(d.get<Logger>()) {}
```

## Getting a dependency

The constructor's parameter holds the dependencies. `d.get<T>()` returns a `T&`, and
compiles **only if `T` is in the class's `keel::uses<...>`**:

```cpp
explicit Exporter(dependencies d)
    : aggregator_(d.get<Aggregator>()),  // OK
      logger_(d.get<Logger>()),          // OK
      database_(d.get<Database>()) {}    // compile error: Database isn't listed
```

```
error: static assertion failed due to requirement 'detail::alwaysFalse<Database>':
keel: get<T>() requires T in this class's keel::uses<...>
```

Rules:

- **Read the dependencies in the constructor and keep what you need**, as references or
  pointers. keel constructs each component after its dependencies and destroys it before
  them, so the references stay valid for the component's whole life, destructor included.
- **The parameter is the only way in.** No component can look up another one it didn't
  declare, and nothing reaches a component through a global or the app.
- **Tests construct a component directly.** `keel::uses<...>` is constructible from one
  value per entry, in order, so `Exporter e({aggregator, logger});` builds it with fakes,
  without keel ([Testing](inspection-and-testing.md#testing-a-component-on-its-own)).

Dependencies can also be optional, on an interface, or on every provider of an interface:
see [Dependencies and interfaces](dependencies.md).

## The composition root

The **composition root** is the one place that lists the application's components,
usually next to `main()`:

```cpp
using ServerParts = keel::composition<keel::external<CliArgs>, HttpServer, Router, Database, Cache, Logger, Config>;
using Server = keel::app<ServerParts>;
```

`keel::composition<...>` lists the parts; `keel::app<...>` is the application built from
them, with its [lifecycle](lifecycle.md) and [execution policy](execution-policies.md).
keel checks the composition **at compile time**: one error per mistake, at each place that
needs it, naming the types. In the requirement text, `<X, Y>` names the types
(`MissingDependency<Router, Database>`: Router needs Database), and the last note is the
line of your code that used the app type.

| Check | What fails | Error |
|---|---|---|
| Every required dependency is composed | `Router` uses `Database`, which isn't listed | `MissingDependency<Router, Database>` |
| No cycles | `A` uses `B`, `B` uses `A` | `DependencyCycle<TypeList<A, B>>` |
| Each component once | `Logger` listed twice | `DuplicateComponent<Logger>` |
| A dependency on one interface has one provider | two components provide `Cache`, and someone needs one `Cache` | `AmbiguousDependency<...>` |
| `keel::all<I>` has a provider | a component uses `keel::all<Sensor>`, no sensor is composed | `MissingProvider<Fusion, Sensor>` |
| The constructor matches the declaration | `dependencies` declared, but the constructor takes something else | `ConstructorMismatch<C, keel::uses<...>>` |
| keel can read the declarations | `using dependencies` left private in a `class` | `PrivateDeclaration<C>` |

[Errors](errors.md) has every check, with the fix for each.

Then keel computes the **construction order** from the dependency graph. The list only
breaks ties: of the components that are ready, the earliest listed goes first. More in
[Composing an application](composition.md).

## Mistakes the compiler can't catch

- **A class with no keel declarations isn't checked for stages.** keel calls `start()` and
  `stop()` only on components whose `lifecycle` lists `keel::start_stop`. A class that
  declares `dependencies`, `ordering` or `provides` and has `start()` and `stop()` but no
  `lifecycle` is a compile error (`UndeclaredLifecycle`). A class with no declarations at
  all is treated as a plain class, and its `start()` is never called.
- **Classes declared from outside get a looser check.** A class whose dependencies are
  declared by specializing `keel::dependencies<C>` takes them as plain constructor
  parameters, and C++20 can't tell `C(Logger&)` from `C(Logger)`: a by-value parameter
  compiles and silently copies
  ([Classes you can't change](dependencies.md#classes-you-cant-change)).
- **A constructor with extra defaulted parameters** (`C(dependencies d, int retries = 3)`)
  matches too; keel never passes them.

## Where next

- [A whole application](walkthrough.md): one program that uses the main features.
- [Dependencies and interfaces](dependencies.md): every kind of dependency.
- [Lifecycle](lifecycle.md): what runs when, and what happens when startup fails.
- [Decisions at runtime](runtime-decisions.md): choosing components by configuration.
- [Patterns](patterns.md): recipes for common situations.
- The [examples](../examples/) are small programs that build and run.
