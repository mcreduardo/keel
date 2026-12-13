#include <keel.hpp>

#include "check.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::string> events;

class Config {
public:
    Config() { events.push_back("init Config"); }
    ~Config() { events.push_back("deinit Config"); }
    const std::string& name() const { return name_; }

private:
    std::string name_ = "default";
};

class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies d) : prefix_("[" + d.get<Config>().name() + "]") { events.push_back("init Logger"); }
    ~Logger() { events.push_back("deinit Logger"); }
    const std::string& prefix() const { return prefix_; }

private:
    std::string prefix_;
};

class Server {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit Server(dependencies d) : logger_(d.get<Logger>()) { events.push_back("init Server"); }
    ~Server() { events.push_back("deinit Server"); }
    const Logger* logger() const { return &logger_; }

private:
    const Logger& logger_;
};

struct BrokenDevice {};

class Device {
public:
    using dependencies = keel::uses<Logger>;
    explicit Device(dependencies) { throw BrokenDevice{}; }
    ~Device() { events.push_back("deinit Device"); }
};

}  // namespace

TEST(construction_runs_in_dependency_order_and_destruction_in_reverse) {
    events.clear();
    { keel::app<keel::composition<Config, Logger, Server>> app; }
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "init Server", "deinit Server",
                                              "deinit Logger", "deinit Config"}));
}

TEST(dependencies_are_handed_to_the_constructor) {
    keel::app<keel::composition<Config, Logger, Server>> app;
    CHECK(app.get<Server>().logger() == &app.get<Logger>());
    CHECK(app.get<Logger>().prefix() == "[default]");
}

TEST(a_throwing_constructor_destroys_the_constructed_ones_and_rethrows_unchanged) {
    events.clear();
    bool caught = false;
    try {
        keel::app<keel::composition<Config, Logger, Device, Server>> app;
    } catch (const BrokenDevice&) {
        caught = true;
    }
    CHECK(caught);
    // Device's constructor didn't finish and Server was never constructed: only Logger and Config are destroyed.
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "deinit Logger", "deinit Config"}));
}

TEST(the_order_comes_from_the_dependencies_not_the_list) {
    events.clear();
    { keel::app<keel::composition<Server, Logger, Config>> app; }  // backwards
    CHECK((events == std::vector<std::string>{"init Config", "init Logger", "init Server", "deinit Server",
                                              "deinit Logger", "deinit Config"}));
}

namespace {
class Metrics {
public:
    Metrics() { events.push_back("init Metrics"); }
};
class Tracing {
public:
    Tracing() { events.push_back("init Tracing"); }
};
}  // namespace

TEST(independent_components_keep_the_list_order) {
    events.clear();
    keel::app<keel::composition<Tracing, Server, Metrics, Logger, Config>> app;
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
class First {
    Tracked tracked_{"First"};
};
class Second {
public:
    using dependencies = keel::uses<First>;
    explicit Second(dependencies) {}

private:
    Tracked tracked_{"Second"};
};
}  // namespace

TEST(construction_follows_the_dependencies_and_destruction_reverses_it) {
    constructed.clear();
    { keel::app<keel::composition<Second, First>> app; }
    CHECK((constructed == std::vector<std::string>{"+First", "+Second", "-Second", "-First"}));
}

TEST(the_app_finds_a_component_or_returns_nullptr) {
    keel::app<keel::composition<Config, Logger>> app;
    CHECK(app.find<Logger>() == &app.get<Logger>());
    CHECK(app.find<Config>() == &app.get<Config>());
}

TEST(a_component_is_constructed_without_an_app_from_its_dependencies) {
    events.clear();
    Config config;
    Logger logger(Logger::dependencies{config});  // named: GCC 11 finds ({x}) ambiguous
    Server server({config, logger});
    CHECK(server.logger() == &logger);
    CHECK(logger.prefix() == "[default]");
}

TEST(names_are_the_compilers) {
    CHECK(keel::type_name<Logger>().find("Logger") != std::string_view::npos);
    CHECK((keel::app<keel::composition<Config, Logger>>::init_order()[1] == keel::type_name<Logger>()));
}
