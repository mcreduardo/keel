#include <keel.hpp>

#include "check.hpp"

#include <span>
#include <string>
#include <vector>

namespace {

std::vector<std::string> events;

struct HealthCheck {
    virtual ~HealthCheck() = default;
    virtual std::string name() const = 0;
};

struct Plugin {
    virtual ~Plugin() = default;
};

// HealthCheck is the second base, so a HealthCheck* to it differs from a pointer to the
// component: all<I>() must hold the subobjects.
struct Labelled {
    virtual ~Labelled() = default;
    int label = 0;
};

class Database : public Labelled, public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    Database() { events.push_back("init Database"); }
    ~Database() override { events.push_back("deinit Database"); }
    std::string name() const override { return "database"; }
};

// Depends on Database, so it comes after it whatever the composition's order.
class Cache : public HealthCheck {
public:
    using dependencies = keel::uses<Database>;
    using provides = keel::implements<HealthCheck>;
    explicit Cache(dependencies) { events.push_back("init Cache"); }
    ~Cache() override { events.push_back("deinit Cache"); }
    std::string name() const override { return "cache"; }
};

class Queue : public HealthCheck {
public:
    using provides = keel::implements<HealthCheck>;
    Queue() { events.push_back("init Queue"); }
    std::string name() const override { return "queue"; }
};

std::vector<std::string> namesOf(std::span<HealthCheck* const> checks) {
    std::vector<std::string> names;
    for (const HealthCheck* check : checks) names.push_back(check->name());
    return names;
}

class HealthEndpoint {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies d) : checks_(d.all<HealthCheck>()) { events.push_back("init HealthEndpoint"); }
    ~HealthEndpoint() {
        // Still usable: the providers are destroyed after this component.
        events.push_back("deinit HealthEndpoint, checks " + std::to_string(namesOf(checks_).size()));
    }

    std::span<HealthCheck* const> checks() const { return checks_; }

private:
    std::span<HealthCheck* const> checks_;
};

class PluginMenu {
public:
    using dependencies = keel::uses<keel::optional<keel::all<Plugin>>>;
    explicit PluginMenu(dependencies d) : entries_(d.all<Plugin>().size()) {}
    std::size_t entries() const { return entries_; }

private:
    std::size_t entries_;
};

class Spellcheck : public Plugin {
public:
    using provides = keel::implements<Plugin>;
};
class Formatter : public Plugin {
public:
    using provides = keel::implements<Plugin>;
};

template <class... Cs>
using App = keel::app<keel::composition<Cs...>>;

}  // namespace

TEST(all_holds_every_provider_in_construction_order) {
    // Listed: Cache before Database, but Cache depends on Database.
    App<HealthEndpoint, Queue, Cache, Database> app;
    CHECK((namesOf(app.get<HealthEndpoint>().checks()) == std::vector<std::string>{"queue", "database", "cache"}));
}

TEST(all_holds_the_interface_subobjects) {
    App<HealthEndpoint, Database> app;
    std::span<HealthCheck* const> checks = app.get<HealthEndpoint>().checks();
    Database& database = app.get<Database>();
    CHECK(checks.size() == 1);
    CHECK(checks[0] == static_cast<HealthCheck*>(&database));
    CHECK(static_cast<void*>(checks[0]) != static_cast<void*>(&database));
}

TEST(every_provider_comes_before_the_component) {
    events.clear();
    { App<HealthEndpoint, Cache, Database> app; }
    CHECK((events == std::vector<std::string>{"init Database", "init Cache", "init HealthEndpoint",
                                              "deinit HealthEndpoint, checks 2", "deinit Cache", "deinit Database"}));
}

TEST(an_optional_all_may_be_empty) {
    {
        App<PluginMenu> app;
        CHECK(app.get<PluginMenu>().entries() == 0);
    }
    {
        App<Formatter, PluginMenu, Spellcheck> app;
        CHECK(app.get<PluginMenu>().entries() == 2);
    }
}

TEST(a_test_hands_a_span_of_fakes) {
    struct Fake : HealthCheck {
        std::string name() const override { return "fake"; }
    } fake;
    HealthCheck* checks[] = {&fake, &fake};
    HealthEndpoint endpoint(HealthEndpoint::dependencies{checks});  // named: GCC 11 finds ({x}) ambiguous
    CHECK((namesOf(endpoint.checks()) == std::vector<std::string>{"fake", "fake"}));
    PluginMenu menu(PluginMenu::dependencies{std::span<Plugin* const>{}});  // named: GCC 11 finds ({x}) ambiguous
    CHECK(menu.entries() == 0);
}

// ---------------------------------------------------------------------------
// An aggregator of HealthCheck provides another interface: listing all<HealthCheck> in a
// provider of HealthCheck would be a cycle.

namespace {

struct HealthReport {
    virtual ~HealthReport() = default;
    virtual std::string summary() const = 0;
};

class AllChecks : public HealthReport {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthReport>;
    explicit AllChecks(dependencies d) : names_(namesOf(d.all<HealthCheck>())) { events.push_back("init AllChecks"); }
    std::string summary() const override {
        std::string out = "all of";
        for (const std::string& n : names_) out += " " + n;
        return out;
    }

private:
    std::vector<std::string> names_;
};

}  // namespace

TEST(an_aggregator_providing_another_interface_gets_every_provider) {
    events.clear();
    App<AllChecks, Queue, Database> app;
    CHECK((events == std::vector<std::string>{"init Queue", "init Database", "init AllChecks"}));
    CHECK(app.get<HealthReport>().summary() == "all of queue database");
}

// ---------------------------------------------------------------------------
// all<T> where T is a component: T itself and the subclasses that inherit its implements<T>.

namespace {

class Clock {
public:
    using provides = keel::implements<Clock>;
    virtual ~Clock() = default;
    virtual int now() const { return 1000; }
};

class FakeClock : public Clock {
public:
    int now() const override { return 1; }
};

class ClockSum {
public:
    using dependencies = keel::uses<keel::all<Clock>>;
    explicit ClockSum(dependencies d) : clocks_(d.all<Clock>()) {}
    int sum() const {
        int total = 0;
        for (const Clock* clock : clocks_) total += clock->now();
        return total;
    }

private:
    std::span<Clock* const> clocks_;
};

}  // namespace

TEST(all_of_a_component_includes_its_subclasses_that_provide_it) {
    App<ClockSum, FakeClock, Clock> app;
    CHECK(app.get<ClockSum>().sum() == 1001);
}

namespace {

class PlainClock {
public:
    int now() const { return 5; }
};

class PlainClockSum {
public:
    using dependencies = keel::uses<keel::all<PlainClock>>;
    explicit PlainClockSum(dependencies d) : clocks_(d.all<PlainClock>()) {}
    std::span<PlainClock* const> clocks() const { return clocks_; }

private:
    std::span<PlainClock* const> clocks_;
};

}  // namespace

TEST(all_of_a_plain_component_holds_it) {
    App<PlainClockSum, PlainClock> app;
    std::span<PlainClock* const> clocks = app.get<PlainClockSum>().clocks();
    CHECK(clocks.size() == 1);
    CHECK(clocks[0] == &app.get<PlainClock>());
}

namespace {

class Watchdog {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Watchdog(dependencies d) : checks_(d.all<HealthCheck>()) {}
    void start() { events.push_back("start Watchdog, checks " + std::to_string(checks_.size())); }
    void stop() noexcept { events.push_back("stop Watchdog, checks " + std::to_string(checks_.size())); }

private:
    std::span<HealthCheck* const> checks_;
};

}  // namespace

TEST(the_span_stays_valid_for_the_components_life) {
    events.clear();
    {
        App<Watchdog, Queue, Database> app;
        app.run([] {});
    }
    CHECK((events == std::vector<std::string>{"init Queue", "init Database", "start Watchdog, checks 2",
                                              "stop Watchdog, checks 2", "deinit Database"}));
}
