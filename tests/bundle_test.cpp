#include <keel.hpp>

#include "check.hpp"

#include <string>
#include <type_traits>
#include <vector>

namespace {

std::vector<std::string> events;

struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};

struct Port {
    int number = 80;
};

class Config {
public:
    using dependencies = keel::uses<Port>;
    explicit Config(dependencies d) : port(d.get<Port>().number) { events.push_back("init Config"); }
    int port;
};

class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) { events.push_back("init Logger"); }
};

class Router {
public:
    using dependencies = keel::uses<Logger>;
    explicit Router(dependencies) { events.push_back("init Router"); }
};

class HttpServer : public Shell {
public:
    using dependencies = keel::uses<Config, Router>;
    using provides = keel::implements<Shell>;
    explicit HttpServer(dependencies d) : config_(d.get<Config>()) { events.push_back("init HttpServer"); }
    int serve() override {
        events.push_back("serve");
        return config_.port;
    }

private:
    const Config& config_;
};

class Metrics {
public:
    using dependencies = keel::uses<Logger>;
    explicit Metrics(dependencies) { events.push_back("init Metrics"); }
};

// Listed against the dependency order on purpose: the order comes from the dependencies.
using Core = keel::bundle<Logger, Config>;
using Http = keel::bundle<HttpServer, Router>;
using Everything = keel::bundle<Http, Core>;  // bundles nest
using Nothing = keel::bundle<>;

template <class... Entries>
using App = keel::app<keel::composition<keel::external<Port>, Entries...>>;
using WebApp = App<Http, Core>;

}  // namespace

TEST(a_bundle_stands_for_its_components) {
    events.clear();
    Port port;
    WebApp app(port);
    CHECK(events == (std::vector<std::string>{"init Config", "init Logger", "init Router", "init HttpServer"}));
}

TEST(bundles_nest_and_mix_with_components) {
    events.clear();
    Port port;
    App<Metrics, Everything, Nothing> app(port);
    CHECK(events == (std::vector<std::string>{"init Config", "init Logger", "init Metrics", "init Router",
                                              "init HttpServer"}));
}

namespace {
class First {
public:
    First() { events.push_back("init First"); }
};
class Second {
public:
    Second() { events.push_back("init Second"); }
};
}  // namespace

TEST(a_bundle_is_expanded_in_place) {
    // First and Second don't depend on each other, so they keep the written order.
    events.clear();
    { keel::app<keel::composition<keel::bundle<First, Second>>> app; }
    CHECK(events == (std::vector<std::string>{"init First", "init Second"}));
    events.clear();
    { keel::app<keel::composition<Second, keel::bundle<keel::bundle<First>>>> app; }
    CHECK(events == (std::vector<std::string>{"init Second", "init First"}));
}

TEST(a_bundle_gives_the_same_order_as_its_components) {
    Port port;
    events.clear();
    { App<HttpServer, Router, Logger, Config> app(port); }
    const std::vector<std::string> flat = events;
    events.clear();
    { App<Everything> app(port); }
    CHECK(events == flat);
}

TEST(an_app_of_bundles_gets_components_and_interfaces) {
    Port port{8080};
    WebApp app(port);
    CHECK(app.get<Config>().port == 8080);
    CHECK(&app.get<Shell>() == static_cast<Shell*>(&app.get<HttpServer>()));
}

TEST(an_app_of_bundles_runs) {
    events.clear();
    Port port;
    WebApp app(port);
    CHECK(app.run(&HttpServer::serve) == 80);
    CHECK(events.back() == "serve");

    WebApp second(port);
    CHECK(second.run(&Shell::serve) == 80);

    WebApp third(port);
    CHECK(third.run([](WebApp& running) { return running.get<Config>().port; }) == 80);

    Port other{9090};
    CHECK(keel::run<WebApp>(&HttpServer::serve, other) == 9090);
    CHECK(keel::run<App<Everything>>([] { return 7; }, port) == 7);
}

// A component in two bundles is listed twice (DuplicateComponent<Logger>), and a bundle
// reached twice is DuplicateBundle<Core>.
template <class... Entries>
inline constexpr bool valid = keel::is_valid<keel::composition<keel::external<Port>, Entries...>>;
static_assert(valid<Core, Http>);
static_assert(valid<Everything>);
static_assert(valid<Everything, Nothing, Metrics>);
static_assert(!valid<Everything, Core>);
static_assert(!valid<Core, keel::bundle<Logger>>);
static_assert(!valid<Http>);  // Router needs Logger, HttpServer needs Config
static_assert(!keel::is_valid<keel::composition<Nothing>>);
