# keel

[![CI](https://github.com/mcreduardo/keel/actions/workflows/ci.yml/badge.svg)](https://github.com/mcreduardo/keel/actions/workflows/ci.yml)

**Structure for C++ applications: components with declared dependencies, a composition
checked by the compiler, and startup and shutdown order computed for you.**

keel is a single C++20 header (under 4,000 lines, standard library only). You split your
application into *components* (the logger, the config, the database pool, the HTTP
server, the device manager), and each component says in its class which other components
it uses. You list the components of your application in one place. keel then:

- **refuses to compile** if a dependency is missing, ambiguous or cyclic: one error per
  mistake, naming the types involved;
- hands each component **only the dependencies it declared**, through its constructor;
- **constructs components in dependency order and destroys them in reverse**, brings them
  up in stages (such as `start()`) once everything exists, and rolls back cleanly when
  startup fails.

It replaces the *god class*: the `Application` object that owns every subsystem, wires them
in one constructor, and whose member order silently decides what is destroyed first. Doing
it by hand, with ordered members or `unique_ptr`s in `main()`, works until it doesn't: the
order is written instead of derived, and nothing checks it.

Components are plain classes: no base class, no macros, no registration. It's a structure
for the program that owns `main()`. It isn't a dependency-injection container;
[Why keel](docs/design.md) explains the difference and compares it with existing C++ DI
libraries.

## A first example

```cpp
#include "keel.hpp"

#include <cstdio>
#include <string>

struct CliArgs {  // owned by main()
    int argc;
    char** argv;
};

class Config {
public:
    using dependencies = keel::uses<CliArgs>;
    explicit Config(dependencies d)
        : name_(d.get<CliArgs>().argc > 1 ? d.get<CliArgs>().argv[1] : "world") {}
    const std::string& name() const { return name_; }

private:
    std::string name_;
};

// Greeter uses Config: declared once, and the constructor receives it.
class Greeter {
public:
    using dependencies = keel::uses<Config>;
    explicit Greeter(dependencies d) : config_(d.get<Config>()) {}  // Config exists already
    void greet() const { std::printf("hello, %s\n", config_.name().c_str()); }

private:
    const Config& config_;
};

// The composition root: every component, in any order. Checked at compile time.
using Hello = keel::app<keel::composition<keel::external<CliArgs>, Greeter, Config>>;

int main(int argc, char** argv) {
    CliArgs args{argc, argv};
    Hello app(args);           // constructs Config, then Greeter
    app.run(&Greeter::greet);  // the components are destroyed with app
}
```

```sh
$ c++ -std=c++20 -I path/to/keel hello.cpp -o hello && ./hello Ada
hello, Ada
```

Remove `Config` from the composition and the program doesn't compile:

```
error: static assertion failed due to requirement 'fixed<keel::detail::MissingDependency<Greeter, Config>>':
keel: missing dependency: the Component in MissingDependency<Component, Dependency> needs Dependency, and
no component of the composition is or provides it.
...
hello.cpp:38:11: note: in instantiation of template class 'keel::app<keel::composition<keel::external<CliArgs>, Greeter>>' requested here
```

`MissingDependency<Greeter, Config>`: Greeter needs Config. The requirement names the
types, and the last note is your line. Call `d.get<Database>()` in `Greeter` without
declaring it, and that doesn't compile either. A test constructs `Greeter` without keel:
`Greeter g(Greeter::dependencies{fakeConfig});`. The [getting started guide](docs/getting-started.md) walks
through a larger program, and [a whole application](docs/walkthrough.md) puts the features
together.

## Features

A component declares what it needs and what it is in nested aliases, each of its own kind:
`dependencies` (`keel::uses<...>`), `ordering` (`keel::after<...>`), `provides`
(`keel::implements<...>`) and `lifecycle` (`keel::stages<...>`). All are optional.

**Every dependency is declared.** Required, optional, or ordering only; the accessor must
match the declaration.

```cpp
class HttpServer {
public:
    using dependencies = keel::uses<Router, Logger, keel::optional<Metrics>>;
    using ordering = keel::after<Migrations>;  // order only: no access

    explicit HttpServer(dependencies d)
        : router_(d.get<Router>()),           // Router&: always there
          metrics_(d.find<Metrics>()) {}      // Metrics*: nullptr if not composed

private:
    Router& router_;
    Metrics* metrics_;
};
```

**The order is derived, and the lifecycle is staged.** Construction in dependency order,
destruction in reverse. Between them, the stages a component opts into (`start()` and
`stop()`, or your own) come up once everything is constructed and go down before anything
is destroyed. A failed startup rolls back what was done and rethrows your exception.
Shutdown can't throw.

```cpp
class Database {
public:
    using dependencies = keel::uses<Config, Logger>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit Database(dependencies d);  // connect; throw to abort startup
    ~Database();                        // disconnect; the Logger is still there
    void start();                       // after every component is constructed
    void stop() noexcept;               // after everything that uses the Database has stopped
};
```

**Interfaces and collections.** Depend on an interface that one component provides, or on
every provider of it. Two providers where one is needed is a compile error.

```cpp
class DiskStorage : public Storage { public: using provides = keel::implements<Storage>; /* ... */ };
class Service { public: using dependencies = keel::uses<Storage>; /* ... */ };                      // the one Storage
class HealthEndpoint { public: using dependencies = keel::uses<keel::all<HealthCheck>>; /* ... */ };  // every HealthCheck
```

And more:

| Feature | In one line |
|---|---|
| [Decisions at runtime](docs/runtime-decisions.md) | configuration picks options before they are built: `keel::boot<...>` comes up first, each `keel::choice<...>` picks one option, and only that is built; requiring what may not be built doesn't compile |
| [Bundles and guards](docs/composition.md) | name groups of components, compose variants, check every variant on every build (`keel::require_valid`) |
| [Stages](docs/lifecycle.md) | `keel::start_stop` or your own stages (homing, calibration), in the order the app lists them; one stage at a time in tests (`keel::testing`) |
| [Execution policies](docs/execution-policies.md) | everything on one thread by default; a slow or thread-bound component on a thread of its own (`keel::own_thread<C>`), or independent components at the same time (`keel::parallel`) |
| [Introspection](docs/inspection-and-testing.md) | the construction order and the graph as compile-time data, timings of every step, the graph for Graphviz |

**Compile time.** A composition of 150 components (up to five dependencies each), with its
app instantiated and run, compiles in about 2 s on top of the standard headers (Apple
clang 17, `-O0`).

## Documentation

| Document | What's in it |
|---|---|
| [Getting started](docs/getting-started.md) | installation, a complete program, components, `keel::uses`, the composition root |
| [A whole application](docs/walkthrough.md) | one program that uses the main features, step by step |
| [Dependencies and interfaces](docs/dependencies.md) | `T`, `optional`, `all`, `optional<all>`, `after`, `implements`, classes you can't change |
| [Lifecycle](docs/lifecycle.md) | constructor, stages, destructor, guarantees, failures and rollback, `run` |
| [Composing an application](docs/composition.md) | `composition`, `app`, `external`, `bundle`, several compositions |
| [Decisions at runtime](docs/runtime-decisions.md) | choosing an implementation (a factory, or `boot` and `choice`), turning a feature off |
| [Execution policies](docs/execution-policies.md) | `sequential`, `own_thread`, `parallel`, thread safety, `keel::disable_async_for_debugging` |
| [Inspecting and testing](docs/inspection-and-testing.md) | `require_valid`, `is_valid`, `result()`, construction order, timings, the DOT graph, testing with fakes, `keel::testing` |
| [Errors](docs/errors.md) | every compile-time diagnostic with its fix, and every runtime `keel::error` |
| [Patterns](docs/patterns.md) | shutdown on a signal, several instances of a class, role interfaces, vendor classes, null objects, fakes, callbacks into a dependent |
| [Reference](docs/reference.md) | API, guarantees, platform notes, limitations |
| [Why keel](docs/design.md) | the problem, what keel is not, other C++ libraries, the core rules |

## Examples

In [`examples/`](examples/). Each is a small program with build and run instructions at the
top; the CMake build compiles all of them and runs them as tests.

| File | Shows |
|---|---|
| [`compose.cpp`](examples/compose.cpp) | components, `keel::uses`, `optional`, the composition root |
| [`interfaces.cpp`](examples/interfaces.cpp) | `implements`, `all`, `optional<all>`, build variants, a test with fakes |
| [`lifecycle.cpp`](examples/lifecycle.cpp) | constructor, stages, destructor, `after`, `run`, rollback of a failed start |
| [`runtime_choices.cpp`](examples/runtime_choices.cpp) | a factory component, `boot`, `choice`, `none`, `keel::run` with a member function |
| [`stages.cpp`](examples/stages.cpp) | a custom stage (homing) driven by `run()`, and `keel::testing::up`/`down` |
| [`named.cpp`](examples/named.cpp) | several instances of one class: `keel::named<Uart, "gps">` |
| [`async.cpp`](examples/async.cpp) | execution policies, `keel::disable_async_for_debugging` |
| [`introspection.cpp`](examples/introspection.cpp) | `init_order()`, `timings()`, `to_dot()` |
| [`bundles.cpp`](examples/bundles.cpp) | `bundle`, several compositions, `require_valid`, `is_valid` |
| [`telemetryd.cpp`](examples/telemetryd.cpp) | a small telemetry agent: several components, no god class |
| [`compile_errors.cpp`](examples/compile_errors.cpp) | every compile-time check: build with `-DKEEL_ERROR=1` … `49` |

## Requirements

- A C++20 compiler and standard library. No other dependencies. No RTTI needed;
  exceptions are used for errors (`-fno-exceptions` is not supported).
- Developed with Apple clang 17 on macOS. CI builds and runs the tests with GCC 11 (Debug)
  and GCC 14 (Debug and Release) on Ubuntu 24.04, Clang 15 (Debug) on Ubuntu 22.04, Clang 21
  (Debug and Release) on Ubuntu 24.04, Apple clang on macOS and MSVC on Windows (Debug and
  Release), plus Debug builds with AddressSanitizer + UndefinedBehaviorSanitizer and with
  ThreadSanitizer (Clang 18, Ubuntu 24.04); see [the workflow](.github/workflows/ci.yml).
- CMake 3.21 or newer to build the tests or use the CMake target.
- With the default limits of GCC and of Clang 17 or newer, an app of 300 components compiles
  and runs, including `result()`, `to_dot()` and a `keel::all<I>` of 300 providers. Older
  Clang needs `-fconstexpr-steps=10000000` at that size, and MSVC needs
  `/constexpr:steps10000000` from around a hundred components. More in
  [platform notes](docs/reference.md#requirements-and-platform-notes).
- On MSVC, most of keel's compile errors show the real types, as on GCC and Clang. A few
  (around bundles and `run(&C::f)` targets) may still show a type as an internal name.

## Using keel

With CMake, as a subdirectory or with `FetchContent`:

```cmake
add_subdirectory(keel)
target_link_libraries(app PRIVATE keel::keel)
```

Or install it and use `find_package`:

```sh
cmake -S keel -B keel-build
cmake --install keel-build --prefix /opt/keel
```

```cmake
find_package(keel 0.3 CONFIG REQUIRED)  # with -DCMAKE_PREFIX_PATH=/opt/keel
target_link_libraries(app PRIVATE keel::keel)
```

The installed package accepts the same minor version only (0.3.x for `0.3`): before 1.0, a
new minor version may change the API. Or copy [`keel.hpp`](keel.hpp) into your project and
include it.

**Threads.** The `keel::own_thread<...>` and `keel::parallel` policies run components on
threads, so keel uses `std::thread`. The `keel::keel` target links `Threads::Threads`;
without CMake, compile and link with `-pthread` on Linux. The default policy,
`keel::sequential`, creates no thread. With another policy, keel takes care of the order;
the thread safety of the components' own code is yours (see
[Execution policies](docs/execution-policies.md#what-threads-require-of-you)).

## Building the tests and examples

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The tests include compile-fail tests: programs that must not compile, each checked for the
expected diagnostic and for exactly one error. `-DKEEL_BUILD_TESTS=OFF` and
`-DKEEL_BUILD_EXAMPLES=OFF` turn the two parts off, and `-DKEEL_INSTALL=OFF` the install
rules (all three are on when keel is the top-level project, off when it is added as a
subdirectory). Sanitizer builds pass their flags through `CMAKE_CXX_FLAGS` and
`CMAKE_EXE_LINKER_FLAGS`, as the CI workflow does.

**Changing keel.** [`keel.hpp`](keel.hpp) is generated: the code lives in
[`include/keel/`](include/keel), where `keel.hpp` includes the parts in `impl/` in order.
Edit those, run `python3 tools/amalgamate.py` to regenerate `keel.hpp`, and commit both.
CI (and the `amalgamate_check` test) fails if `keel.hpp` is out of date. To regenerate it
on every commit, enable the pre-commit hook once per clone: `git config core.hooksPath tools/hooks`.

Changes are listed in [CHANGELOG.md](CHANGELOG.md).

## License

[MIT](LICENSE)

## AI Usage Disclaimer

Portions of this repository - including code, comments, and documentation - were generated or assisted by artificial intelligence tools.

All AI-generated outputs have been manually reviewed, tested, and refined by the project maintainers to ensure accuracy, security, and compliance with the repository's licensing terms.
