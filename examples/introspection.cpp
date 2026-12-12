// introspection: what an app can tell you about itself.
//
//   app::init_order()            the construction order, a compile-time constant
//   composition<...>::result()   the whole graph as data, at compile time
//   app::timings()               how long each constructor, stage step and destructor took
//   app::to_dot()                the dependency graph, for Graphviz
//
// Build: c++ -std=c++20 -I.. introspection.cpp -o introspection     (Linux: add -pthread)
// Run:   ./introspection
//        ./introspection dot | dot -Tsvg -o graph.svg

#include "keel.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <string_view>
#include <thread>

struct HealthCheck {
    virtual ~HealthCheck() = default;
    virtual bool healthy() const = 0;
};

void work(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

class Config {
public:
    Config() { work(5); }
};

class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) { work(2); }
};

class Database : public HealthCheck {
public:
    using dependencies = keel::uses<Config, Logger>;
    using provides = keel::implements<HealthCheck>;
    explicit Database(dependencies) { work(30); }  // connect
    ~Database() override { work(10); }             // disconnect
    bool healthy() const override { return true; }
};

class Cache : public HealthCheck {
public:
    using dependencies = keel::uses<Logger, keel::optional<Database>>;
    using provides = keel::implements<HealthCheck>;
    explicit Cache(dependencies) { work(15); }
    bool healthy() const override { return true; }
};

class Metrics {
public:
    using dependencies = keel::uses<Logger>;
    using ordering = keel::after<Database>;
    explicit Metrics(dependencies) {}
};

class HealthEndpoint {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>, Logger>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit HealthEndpoint(dependencies) {}
    void start() { work(1); }
    void stop() noexcept { work(1); }
};

using Parts = keel::composition<HealthEndpoint, Metrics, Cache, Database, Logger, Config>;
using Service = keel::app<Parts>;

// The order is known at compile time: check it without running anything.
static_assert(Service::init_order()[0] == "Config");
static_assert(Service::init_order()[1] == keel::type_name<Logger>());
static_assert(Service::init_order().back() == "HealthEndpoint");
// So is the graph: HealthEndpoint (last) depends on every HealthCheck.
static_assert(Parts::result().nodes.back().name == "HealthEndpoint");
static_assert(Parts::result().edges.size() == 10);

int main(int argc, char** argv) try {
    Service app;

    if (argc > 1 && std::string_view(argv[1]) == "dot") {
        std::fputs(app.to_dot().c_str(), stdout);  // usable before run(), too
        return 0;
    }

    std::printf("init order:");
    for (std::string_view name : Service::init_order()) {
        std::printf(" %.*s", static_cast<int>(name.size()), name.data());
    }
    std::printf("\n");

    app.run([] {});

    // Real measurements (steady_clock): they differ from run to run, and sleep_for may take
    // longer than asked. The destructors ("destroy") run later, when app goes out of scope.
    std::printf("timings:\n");
    for (const keel::timing& t : app.timings()) {
        const double ms = std::chrono::duration<double, std::milli>(t.duration).count();
        const std::string_view step = keel::to_string(t.step);
        std::printf("  %-9.*s %-10.*s %-15.*s %6.1f ms%s\n", static_cast<int>(step.size()), step.data(),
                    static_cast<int>(t.stage.size()), t.stage.data(), static_cast<int>(t.component.size()),
                    t.component.data(), ms, t.failed ? "  (failed)" : "");
    }
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
