// interfaces: depending on interfaces instead of concrete components.
//
//   using provides = keel::implements<I>     this component implements I (and derives from it)
//   I in keel::uses<...>                     the one provider of I (two: compile error)
//   keel::all<I>                             every provider of I, at least one
//   keel::optional<keel::all<I>>             every provider of I, possibly none
//
// The build variant is chosen in the composition root, and the "test" composes a smaller
// app with fakes. A component that provides itself (Clock) can be replaced by a subclass.
//
// Build: c++ -std=c++20 -I.. interfaces.cpp -o interfaces     (Linux: add -pthread)
//        add -DUSE_MEMORY_STORAGE for the other storage
// Run:   ./interfaces

#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <span>
#include <string>

// Interfaces: plain abstract classes.
struct Storage {
    virtual ~Storage() = default;
    virtual void put(const std::string& key, const std::string& value) = 0;
    virtual std::string describe() const = 0;
};

struct HealthCheck {
    virtual ~HealthCheck() = default;
    virtual bool healthy() const = 0;
    virtual std::string name() const = 0;
};

struct Plugin {
    virtual ~Plugin() = default;
    virtual std::string name() const = 0;
};

// A component that provides itself: its subclasses inherit the declaration, so a test can
// compose a FakeClock in its place.
class Clock {
public:
    using provides = keel::implements<Clock>;
    virtual ~Clock() = default;
    virtual long now() const { return 1700000000; }
};

// Two implementations of Storage; an app composes one of them. DiskStorage is also a
// HealthCheck.
class DiskStorage : public Storage, public HealthCheck {
public:
    using provides = keel::implements<Storage, HealthCheck>;
    void put(const std::string& key, const std::string&) override { std::printf("  disk: put %s\n", key.c_str()); }
    std::string describe() const override { return "disk"; }
    bool healthy() const override { return true; }
    std::string name() const override { return "disk"; }
};

class MemoryStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
    void put(const std::string& key, const std::string&) override { std::printf("  memory: put %s\n", key.c_str()); }
    std::string describe() const override { return "memory"; }
};

class Network : public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    bool healthy() const override { return true; }
    std::string name() const override { return "network"; }
};

class Compression : public Plugin {
public:
    using provides = keel::implements<Plugin>;
    std::string name() const override { return "compression"; }
};

// Depends on whichever Storage is composed, on every HealthCheck (at least one: a service
// with nothing to report health about is a composition mistake), and on any plugins.
class Service {
public:
    using dependencies = keel::uses<Storage, Clock, keel::all<HealthCheck>, keel::optional<keel::all<Plugin>>>;
    explicit Service(dependencies d)
        : storage_(d.get<Storage>()), clock_(d.get<Clock>()), checks_(d.all<HealthCheck>()),
          plugins_(d.all<Plugin>()) {
        std::printf("  service: using %s storage\n", storage_.describe().c_str());
    }

    void handle() {
        storage_.put("answer@" + std::to_string(clock_.now()), "42");
        for (const HealthCheck* check : checks_) {
            std::printf("  health %-8s %s\n", check->name().c_str(), check->healthy() ? "ok" : "FAIL");
        }
        std::printf("  %zu plugin(s)\n", plugins_.size());
    }

private:
    Storage& storage_;
    const Clock& clock_;
    std::span<HealthCheck* const> checks_;  // never empty; valid as long as the Service
    std::span<Plugin* const> plugins_;      // possibly empty
};

// The build variant is chosen in the composition root, not inside the components.
#ifdef USE_MEMORY_STORAGE
using SelectedStorage = MemoryStorage;
#else
using SelectedStorage = DiskStorage;
#endif

// Test fakes: the same interfaces, recording the calls.
class FakeStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
    void put(const std::string& key, const std::string&) override { lastKey = key; }
    std::string describe() const override { return "fake"; }
    std::string lastKey;
};

class FakeHealth : public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    bool healthy() const override { return true; }
    std::string name() const override { return "fake"; }
};

class FakeClock : public Clock {  // provides Clock: the declaration is inherited
public:
    long now() const override { return 42; }
};

using Production = keel::app<keel::composition<Service, SelectedStorage, Network, Compression, Clock>>;
// Without FakeHealth this doesn't compile: Service needs at least one HealthCheck.
using Test = keel::app<keel::composition<Service, FakeStorage, FakeHealth, FakeClock>>;

// keel::app<keel::composition<Service, DiskStorage, MemoryStorage, Clock>>
//   compile error: AmbiguousDependency<Service, Storage, TypeList<DiskStorage, MemoryStorage>>

int main() try {
    std::printf("== production\n");
    {
        Production app;
        app.get<Service>().handle();
        std::printf("  root sees %s storage\n", app.get<Storage>().describe().c_str());  // by interface
    }

    std::printf("== test: Service with fakes, nothing else\n");
    {
        Test app;
        app.get<Service>().handle();
        std::printf("  fake recorded: %s\n", app.get<FakeStorage>().lastKey.c_str());
    }

    std::printf("== unit test: no app, the dependencies passed by hand\n");
    {
        FakeStorage storage;
        FakeClock clock;
        FakeHealth health;
        HealthCheck* checks[] = {&health};
        Service service({storage, clock, checks, {}});  // in keel::uses<...> order; no plugins
        service.handle();
        std::printf("  fake recorded: %s\n", storage.lastKey.c_str());
    }
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
