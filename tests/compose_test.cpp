#include <keel.hpp>

#include "check.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::string> events;

class Config : public keel::Component<> {
public:
    Config() { events.push_back("init Config"); }
    explicit Config(std::string name) : name_(std::move(name)) { events.push_back("init Config"); }
    ~Config() override { events.push_back("deinit Config"); }
    const std::string& name() const { return name_; }

private:
    std::string name_ = "default";
};

class Logger : public keel::Component<Config> {
public:
    Logger() : prefix_("[" + getComponent<Config>().name() + "]") { events.push_back("init Logger"); }
    ~Logger() override { events.push_back("deinit Logger"); }
    const std::string& prefix() const { return prefix_; }

private:
    std::string prefix_;
};

class Server : public keel::Component<Config, Logger> {
public:
    Server() { events.push_back("init Server"); }
    ~Server() override { events.push_back("deinit Server"); }
    const Logger* logger() const { return &logger_; }

private:
    const Logger& logger_ = getComponent<Logger>();
};

struct BrokenDevice {};

class Device : public keel::Component<Logger> {
public:
    Device() { throw BrokenDevice{}; }
    ~Device() override { events.push_back("deinit Device"); }
};

}  // namespace

TEST(construction_runs_in_dependency_order_and_destruction_in_reverse) {
    events.clear();
    { auto app = keel::compose<Config, Logger, Server>(); }
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "init Server", "deinit Server",
                                              "deinit Logger", "deinit Config"}));
}

TEST(dependencies_are_reachable_from_the_constructor) {
    events.clear();
    auto app = keel::compose<Config, Logger, Server>(std::string("telemetryd"));
    CHECK(app.getComponent<Server>().logger() == &app.getComponent<Logger>());
    CHECK(app.getComponent<Logger>().prefix() == "[telemetryd]");
}

TEST(arguments_go_to_the_components_that_take_them) {
    auto app = keel::compose<Config, Logger>(std::string("edge"));
    CHECK(app.getComponent<Config>().name() == "edge");  // Logger was default-constructed
}

TEST(a_throwing_constructor_destroys_the_constructed_ones_and_rethrows_unchanged) {
    events.clear();
    bool caught = false;
    try {
        auto app = keel::compose<Config, Logger, Device, Server>();
    } catch (const BrokenDevice&) {
        caught = true;
    }
    CHECK(caught);
    // Device's constructor didn't finish and Server was never constructed: only Logger and Config are destroyed.
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "deinit Logger", "deinit Config"}));
}

TEST(the_order_comes_from_the_dependencies_not_the_list) {
    events.clear();
    { auto app = keel::compose<Server, Logger, Config>(); }  // backwards
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "init Server", "deinit Server",
                                              "deinit Logger", "deinit Config"}));
}

namespace {
class Metrics : public keel::Component<> {
public:
    Metrics() { events.push_back("init Metrics"); }
};
class Tracing : public keel::Component<> {
public:
    Tracing() { events.push_back("init Tracing"); }
};
}  // namespace

TEST(independent_components_keep_the_list_order) {
    events.clear();
    auto app = keel::compose<Tracing, Server, Metrics, Logger, Config>();
    CHECK((events == std::vector<std::string>{"init Tracing", "init Metrics", "init Config", "init Logger",
                                              "init Server"}));
}

namespace {
std::vector<std::string> constructed;
struct Tracked {
    explicit Tracked(const char* name) : name_(name) { constructed.push_back(std::string("+") + name_); }
    ~Tracked() { constructed.push_back(std::string("-") + name_); }
    const char* name_;
};
class First : public keel::Component<> {
    Tracked tracked_{"First"};
};
class Second : public keel::Component<First> {
    Tracked tracked_{"Second"};
};
}  // namespace

TEST(construction_follows_the_dependencies_and_destruction_reverses_it) {
    constructed.clear();
    { auto app = keel::compose<Second, First>(); }
    CHECK((constructed == std::vector<std::string>{"+First", "+Second", "-Second", "-First"}));
}

TEST(components_know_their_names) {
    auto app = keel::compose<Config, Logger>();
    CHECK(app.getComponent<Logger>().componentName().find("Logger") != std::string_view::npos);
}
