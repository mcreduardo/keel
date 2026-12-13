# Patterns

[keel](../README.md) › docs › Patterns

Recipes for situations keel deliberately has no feature for. Each one is plain C++ on top
of the existing declarations.

## Running until SIGINT or SIGTERM

A service runs until it is told to stop. `run(fn)` brings the stages up, calls `fn`, and
brings the stages down **after `fn` returns**; the components are destroyed with the app.
So `fn` waits for the signal:

```cpp
#include <atomic>
#include <chrono>
#include <csignal>
#include <thread>

namespace {
std::atomic<bool> shutdownRequested{false};  // lock-free: safe to set from a signal handler

extern "C" void onSignal(int) { shutdownRequested = true; }
}  // namespace

void waitForShutdownSignal() {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    while (!shutdownRequested) std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

using Server = keel::app<keel::composition<keel::external<CliArgs>, HttpServer, Router, Database, Logger, Config>>;

int main(int argc, char** argv) try {
    CliArgs args{argc, argv};
    Server server(args);
    server.run(waitForShutdownSignal);  // the components serve on their own threads meanwhile
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
```

The components do their work on threads they start in `start()` and join in `stop()`
([below](#work-that-runs-until-shutdown)). A program whose main thread does the work (a
frame loop, say) checks the flag in its loop instead: `app.run(&Game::loop)`. On POSIX,
`sigwait` on a blocked signal set is an alternative to polling the flag.

## Several instances of the same class

A component type exists once per application. For several instances of one class, give
each instance its own type. **`keel::named<T, "name">`** does that: a distinct subclass of
`T` that passes its name to `T`'s constructor, `T(dependencies d, std::string_view
instance)`, so each instance can read its own settings:

```cpp
// One class, an instance per port: each reads its own section of the configuration.
class Uart {
public:
    using dependencies = keel::uses<Config>;
    Uart(dependencies d, std::string_view instance) : device_(d.get<Config>().get(std::string(instance) + ".device")) {}

private:
    std::string device_;
};

using GpsUart = keel::named<Uart, "gps">;
using RadioUart = keel::named<Uart, "radio">;

class GpsReceiver {
public:
    using dependencies = keel::uses<GpsUart, Logger>;
    explicit GpsReceiver(dependencies d);
};
class RadioModem {
public:
    using dependencies = keel::uses<RadioUart>;
    explicit RadioModem(dependencies d);
};

using Flight = keel::app<keel::composition<Config, Logger, GpsUart, RadioUart, GpsReceiver, RadioModem>>;
```

- Each `keel::named<T, "...">` is its own component type, with its own entry in
  `init_order()`. Its name is the compiler's spelling of the specialization (Clang:
  `keel::named<Uart, fixed_string<4>{"gps"}>`).
- `GpsUart::instance` is the name, as a `std::string_view`.
- `T` declares `dependencies` (and may declare the rest); `keel::named` inherits them. A `T`
  that declares no `dependencies` takes `keel::uses<>`: `T(keel::uses<>, std::string_view)`.
  Without the constructor, the error is `ConstructorMismatch<keel::named<T, ...>, ...>`. `T`
  itself isn't composed.
- `keel::named` is a small utility on top of the public declarations, not part of the
  framework: the same can be written by hand.

When the instances differ by type rather than by a string (an address, a pin), make the
component a template and give each instance a tag, which can carry its settings:

```cpp
struct FrontImu { static constexpr std::uint8_t address = 0x68; };
struct RearImu { static constexpr std::uint8_t address = 0x69; };

template <class Position>
class Mpu6050 : public Sensor {
public:
    using dependencies = keel::uses<Bus>;
    using provides = keel::implements<Sensor>;
    explicit Mpu6050(dependencies d) : bus_(d.get<Bus>()) { open(Position::address); }

private:
    void open(std::uint8_t address);
    Bus& bus_;
};

class Recorder {  // records every sensor
public:
    using dependencies = keel::uses<keel::all<Sensor>>;
    explicit Recorder(dependencies d);
};

using App = keel::app<keel::composition<Mpu6050<FrontImu>, Mpu6050<RearImu>, Recorder, Bus>>;
```

Each instantiation is its own component type (`Mpu6050<FrontImu>`).

## Picking one of several providers: role interfaces

With two IMUs composed, a plain `Imu` dependency is ambiguous. A component that needs a
*specific* one depends on a **role**: a small interface template derived from the
interface. Each sensor provides both the interface and its role:

```cpp
struct Imu {
    virtual ~Imu() = default;
    virtual Vector3 acceleration() const = 0;
};

template <class Mount>
struct MountedImu : Imu {};  // "the IMU at this mount"

template <class Mount>
class Bmi088 : public MountedImu<Mount> {
public:
    using dependencies = keel::uses<SpiBus>;
    using provides = keel::implements<Imu, MountedImu<Mount>>;
    explicit Bmi088(dependencies d);
    Vector3 acceleration() const override;
};

class Odometry {  // exactly the front one
public:
    using dependencies = keel::uses<MountedImu<Front>>;
    explicit Odometry(dependencies d);
};
class Fusion {  // all of them, at least one
public:
    using dependencies = keel::uses<keel::all<Imu>>;
    explicit Fusion(dependencies d);
};

using Robot = keel::app<keel::composition<Bmi088<Front>, Bmi088<Rear>, Odometry, Fusion, SpiBus>>;
```

A robot variant without a front IMU then fails to compile, naming `Odometry` and
`MountedImu<Front>`. A simulator provides `SimImu<Front>` with the same roles, and
`Odometry` doesn't change.

## Vendor classes

A library class whose constructor takes plain values (an endpoint, a timeout) rather than
components becomes a component by **subclassing** it: the subclass declares its
dependencies and adds the constructor that reads the values from them. `provides` lets
dependents ask for the vendor type itself:

```cpp
namespace opcua {  // a vendor library: no keel, can't be changed
class Session {
public:
    Session(const std::string& endpoint, int timeoutMs);
};
class Client {
public:
    explicit Client(Session& session);
    void beginSubscriptions();
    void endSubscriptions() noexcept;
};
}  // namespace opcua

// The subclass adds the constructor keel calls, reading plain values from components.
class PlantSession : public opcua::Session {
public:
    using dependencies = keel::uses<Config>;
    explicit PlantSession(dependencies d)
        : opcua::Session(d.get<Config>().get("opcua.endpoint"), std::stoi(d.get<Config>().get("opcua.timeout_ms"))) {}
};

class PlantClient : public opcua::Client {
public:
    using dependencies = keel::uses<PlantSession>;
    using provides = keel::implements<opcua::Client>;  // dependents can ask for the vendor type
    using lifecycle = keel::stages<keel::start_stop>;

    explicit PlantClient(dependencies d) : opcua::Client(d.get<PlantSession>()) {}
    void start() { beginSubscriptions(); }
    void stop() noexcept { endSubscriptions(); }
};
```

A class that takes only components as references can also be declared from outside, with
no subclass ([Classes you can't change](dependencies.md#classes-you-cant-change)). For a
`final` class, or one that only a factory function creates, write a component that owns it
(has-a) and forwards to it.

## Waiting between stages

The app has no `start()` or `stop()`: `run` brings every stage up in order. When a stage
must wait for something (an operator's confirmation before an arm homes, a network link
before a recorder starts), the wait goes in the component's stage function, which may block
or throw (`Home` is the stage from [Lifecycle](lifecycle.md#writing-a-stage)):

```cpp
class OperatorPanel {
public:
    bool confirm(std::string_view question);  // blocks until the operator answers
};
class ArmDriver {
public:
    using dependencies = keel::uses<Fieldbus, OperatorPanel>;
    using lifecycle = keel::stages<Home, keel::start_stop>;

    explicit ArmDriver(dependencies d) : panel_(d.get<OperatorPanel>()) {}
    void home() {
        if (!panel_.confirm("Home the arm?")) throw std::runtime_error("homing declined");
        // move to the reference switches ...
    }
    void park() noexcept;
    void start();
    void stop() noexcept;

private:
    OperatorPanel& panel_;
};
```

If the operator declines, `home()` throws; the components already homed park, and `run`
rethrows. Tests that need to stop between stages use
[`keel::testing`](inspection-and-testing.md#one-stage-at-a-time-keeltesting).

## Switching a feature off with a null object

When dependents require an interface and the feature must be off in some configurations,
provide a do-nothing implementation of the interface (drop uploads, skip metrics), and let
one component create the real one or the do-nothing one from configuration, or make both
options of a `keel::choice<...>`. Dependents keep calling the interface either way. The
example is in [Decisions at runtime](runtime-decisions.md#turning-a-feature-off).

## Fakes for tests

A fake implements the same interface as the real component, and a test passes it to the
constructor or composes it instead ([Testing](inspection-and-testing.md#testing-a-component-on-its-own)).
For a concrete component without an interface, let it provide itself; then a subclass can
replace it:

```cpp
class Clock {
public:
    using provides = keel::implements<Clock>;
    virtual ~Clock() = default;
    virtual std::chrono::system_clock::time_point now() const { return std::chrono::system_clock::now(); }
};

class FakeClock : public Clock {
public:
    std::chrono::system_clock::time_point now() const override { return fixed; }
    std::chrono::system_clock::time_point fixed{};
};
```

## Work that runs until shutdown

A stage's `up` must return. A component that serves, polls or consumes until shutdown
starts its own thread in `start()` and joins it in `stop()`:

```cpp
class Poller {
public:
    using dependencies = keel::uses<Device, Logger>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit Poller(dependencies d) : device_(d.get<Device>()) {}

    void start() {
        thread_ = std::jthread([this](std::stop_token stop) {
            while (!stop.stop_requested()) device_.poll();
        });
    }
    void stop() noexcept {
        thread_.request_stop();
        thread_.join();  // before Device is stopped: the thread may still use it until here
    }

private:
    Device& device_;
    std::jthread thread_;
};
```

Joining in `stop()` keeps the thread's use of `Device` safe: `stop()` runs before any of
the component's dependencies is stopped or destroyed.

## Callbacks into a dependent

A provider that calls back into the components using it (an event source, a timer, a cycle
broken by a callback) hands out a subscription object whose destructor unsubscribes. The
dependent keeps it as a member:

```cpp
class Ticker {
public:
    class Subscription {
    public:
        Subscription(Ticker& ticker, int id) : ticker_(ticker), id_(id) {}
        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;
        ~Subscription() { ticker_.callbacks_.erase(id_); }

    private:
        Ticker& ticker_;
        int id_;
    };

    [[nodiscard]] Subscription subscribe(std::function<void()> fn) {
        callbacks_.emplace(nextId_, std::move(fn));
        return Subscription(*this, nextId_++);
    }

private:
    std::map<int, std::function<void()>> callbacks_;  // called from start() to stop()
    int nextId_ = 0;
};

class Display {
public:
    using dependencies = keel::uses<Ticker>;
    explicit Display(dependencies d) : subscription_(d.get<Ticker>().subscribe([this] { refresh(); })) {}

private:
    void refresh();
    Ticker::Subscription subscription_;
};
```

The `Ticker` is constructed before the `Display` and destroyed after it, so the
subscription can always unsubscribe, and the `Ticker` never calls a destroyed `Display`.
The `Ticker`'s activity ends in its `stop()`, before any destructor runs, so the destructor
doesn't race with a callback. The callback can still run between the `Display`'s `stop()`
and the `Ticker`'s; if that matters, have the callback check a flag that `stop()` clears.

## Hot paths without virtual calls

Interfaces cost a virtual call. Where that matters, depend on concrete types, and make the
dependent a template so that variants can plug in different types:

```cpp
template <class Gateway>
class Strategy {
public:
    using dependencies = keel::uses<OrderBook, Gateway>;
    explicit Strategy(dependencies d) : book_(d.template get<OrderBook>()), gateway_(d.template get<Gateway>()) {}

private:
    OrderBook& book_;
    Gateway& gateway_;  // a direct call, no virtual dispatch
};

using Live = keel::app<keel::composition<Common, ExchangeGateway, Strategy<ExchangeGateway>>>;
using Replay = keel::app<keel::composition<Common, SimulatedExchange, Strategy<SimulatedExchange>>>;
```

In a template, `d` is a dependent name: write `d.template get<T>()`. Each instantiation is
checked by its own composition. Keep the references the constructor gets; there is no
lookup after construction.

## Build variants and subcommands

Production, simulator and test builds, or one composition per command-line subcommand, are
different `keel::app` types chosen in `main()`, each with a guard. See
[Several compositions in one program](composition.md#several-compositions-in-one-program).

## Per-request or short-lived objects

They are not components. Components create and own them: a request handler creates a
transaction per request, a frame loop creates per-frame state.

## One header per component

Put each component in its own header, with its declarations at the top of the class (the
dependencies forward-declared). The header then documents what the component needs, and
code review shows every new dependency.
