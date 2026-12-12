#include <keel.hpp>

#include "check.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace {

std::vector<std::string> trace;

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Port {
    int number = 80;
};

class Config {
public:
    using dependencies = keel::uses<Port>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Config(dependencies d) : port(d.get<Port>().number) { trace.push_back("init Config"); }
    ~Config() { trace.push_back("deinit Config"); }
    void start() { trace.push_back("start Config"); }
    void stop() noexcept { trace.push_back("stop Config"); }
    int port;
};

class Server {
public:
    using dependencies = keel::uses<Config>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Server(dependencies d) : config_(d.get<Config>()) { trace.push_back("init Server"); }
    ~Server() { trace.push_back("deinit Server"); }
    void start() { trace.push_back("start Server"); }
    void stop() noexcept { trace.push_back("stop Server"); }

    int serve() {
        trace.push_back("serve");
        return config_.port;
    }
    int port() const { return config_.port; }
    int portNoexcept() noexcept { return config_.port; }
    int overloaded() { return 1; }
    int overloaded(int n) { return n; }
    void fail() { throw Failure("serve failed"); }

private:
    const Config& config_;
};

class BadStart {
public:
    using dependencies = keel::uses<Config>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit BadStart(dependencies) {}
    void start() { throw Failure("start BadStart"); }
    void stop() noexcept {}
};

using Parts = keel::composition<keel::external<Port>, Server, Config>;
using ServerApp = keel::app<Parts>;
using ConfigApp = keel::app<keel::composition<keel::external<Port>, Config>>;
using Strings = std::vector<std::string>;
// app.run(): the app still exists afterwards. keel::run(): it is destroyed too.
const Strings ran{"init Config", "init Server", "start Config", "start Server", "serve", "stop Server", "stop Config"};
const Strings fullRun{"init Config", "init Server", "start Config", "start Server", "serve",
                      "stop Server", "stop Config", "deinit Server", "deinit Config"};

}  // namespace

TEST(run_calls_a_callable_with_no_arguments_between_start_and_stop) {
    trace.clear();
    Port port;
    ServerApp app(port);
    app.run([] { trace.push_back("serve"); });
    CHECK(trace == ran);
}

TEST(run_passes_the_app_to_a_callable_that_takes_it) {
    trace.clear();
    Port port;
    ServerApp app(port);
    int number = app.run([](ServerApp& running) { return running.get<Server>().serve(); });
    CHECK(number == 80);
    CHECK(trace == ran);
}

TEST(run_passes_the_app_to_a_generic_lambda) {
    Port port;
    ServerApp app(port);
    CHECK(app.run([](auto& running) { return std::is_same_v<decltype(running), ServerApp&>; }));
}

TEST(run_prefers_the_app_when_the_callable_also_takes_nothing) {
    Port port;
    ServerApp app(port);
    CHECK(app.run([](auto&&... args) { return sizeof...(args); }) == 1);
}

TEST(run_calls_a_function_object) {
    struct Entry {
        int operator()(ServerApp& running) const { return running.get<Config>().port; }
    };
    Port port{8080};
    ServerApp app(port);
    CHECK(app.run(Entry{}) == 8080);
}

TEST(run_calls_a_member_function_on_its_component) {
    trace.clear();
    Port port{8080};
    ServerApp app(port);
    CHECK(app.run(&Server::serve) == 8080);
    CHECK(trace == ran);
}

TEST(run_calls_a_const_member_function) {
    Port port{8080};
    ServerApp app(port);
    CHECK(app.run(&Server::port) == 8080);
}

TEST(run_calls_a_noexcept_member_function) {
    Port port{8080};
    ServerApp app(port);
    CHECK(app.run(&Server::portNoexcept) == 8080);
}

TEST(run_picks_the_overload_without_arguments) {
    Port port;
    ServerApp app(port);
    CHECK(app.run(&Server::overloaded) == 1);
    CHECK(keel::run<ServerApp>(&Server::overloaded, port) == 1);
}

TEST(run_returns_what_the_callable_returns) {
    Port port;
    ConfigApp app(port);
    int value = 7;
    static_assert(std::is_same_v<decltype(app.run([&value]() -> int& { return value; })), int&>);
    CHECK(&app.run([&value]() -> int& { return value; }) == &value);
}

TEST(run_brings_the_stages_down_when_the_callable_throws) {
    trace.clear();
    Port port;
    ServerApp app(port);
    std::string error;
    try {
        app.run(&Server::fail);
    } catch (const Failure& e) {
        error = e.what();
    }
    CHECK(error == "serve failed");
    CHECK((trace == Strings{"init Config", "init Server", "start Config", "start Server", "stop Server",
                            "stop Config"}));
}

TEST(run_does_not_call_the_callable_when_a_stage_fails) {
    trace.clear();
    Port port;
    keel::app<keel::composition<keel::external<Port>, Config, BadStart>> app(port);
    bool called = false;
    std::string error;
    try {
        app.run([&called] { called = true; });
    } catch (const Failure& e) {
        error = e.what();
    }
    CHECK(!called);
    CHECK(error == "start BadStart");
    CHECK((trace == Strings{"init Config", "start Config", "stop Config"}));
}

TEST(run_after_a_run_or_with_a_stage_up_is_an_error) {
    Port port;
    {
        ConfigApp app(port);
        keel::testing::up<keel::start_stop>(app);
        CHECK_THROWS(app.run([] {}));
    }
    {
        ConfigApp app(port);
        app.run([] {});
        CHECK_THROWS(app.run([] {}));
    }
}

TEST(keel_run_constructs_runs_and_destroys_the_app) {
    trace.clear();
    Port port{9090};
    CHECK(keel::run<ServerApp>(&Server::serve, port) == 9090);
    CHECK(trace == fullRun);
}

TEST(keel_run_returns_by_value) {
    // The app is destroyed when keel::run returns, so a reference result is copied out.
    Port port;
    int value = 7;
    static_assert(std::is_same_v<decltype(keel::run<ConfigApp>([&value]() -> int& { return value; }, port)), int>);
    CHECK(keel::run<ConfigApp>([&value]() -> int& { return value; }, port) == 7);
}

TEST(keel_run_runs_a_void_callable) {
    trace.clear();
    Port port;
    keel::run<ServerApp>([] { trace.push_back("serve"); }, port);
    CHECK(trace == fullRun);
}

TEST(keel_run_returns_move_only_results) {
    Port port;
    auto p = keel::run<ConfigApp>([] { return std::make_unique<int>(3); }, port);
    CHECK(*p == 3);
}

TEST(keel_run_without_externals) {
    struct Alone {};
    CHECK(keel::run<keel::app<keel::composition<Alone>>>([] { return 5; }) == 5);
}
