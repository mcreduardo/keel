#include <keel.hpp>

#include "check.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {

std::vector<std::string> events;

class Metrics : public keel::Component<> {
public:
    Metrics() { events.push_back("init Metrics"); }
    ~Metrics() override { events.push_back("deinit Metrics"); }
};

class Router : public keel::Component<> {
public:
    Router() { events.push_back("init Router"); }
};

class HttpServer : public keel::Component<Router, keel::Optional<Metrics>> {
public:
    HttpServer() { events.push_back("init HttpServer"); }
    ~HttpServer() override {
        // Still reachable here: Metrics is destroyed after this component.
        events.push_back(findComponent<Metrics>() != nullptr ? "deinit HttpServer, Metrics found"
                                                              : "deinit HttpServer");
    }

    Metrics* metrics() const { return metrics_; }
    Metrics* findNow() const { return findComponent<Metrics>(); }

private:
    Metrics* metrics_ = findComponent<Metrics>();
};

}  // namespace

TEST(an_absent_optional_dependency_is_nullptr) {
    events.clear();
    {
        auto app = keel::compose<Router, HttpServer>();
        CHECK(app.getComponent<HttpServer>().metrics() == nullptr);
    }
    CHECK((events == std::vector<std::string>{"init Router", "init HttpServer", "deinit HttpServer"}));
}

TEST(a_composed_optional_dependency_is_found_and_constructed_first) {
    events.clear();
    {
        auto app = keel::compose<HttpServer, Router, Metrics>();  // Metrics listed last
        CHECK(app.getComponent<HttpServer>().metrics() == &app.getComponent<Metrics>());
    }
    // Construction and destruction both follow the optional dependency.
    CHECK((events == std::vector<std::string>{"init Router", "init Metrics", "init HttpServer",
                                              "deinit HttpServer, Metrics found", "deinit Metrics"}));
}

TEST(find_component_from_a_component_an_app_did_not_construct_is_an_error) {
    auto absent = keel::compose<Router, HttpServer>();
    CHECK(absent.getComponent<HttpServer>().findNow() == nullptr);
    auto present = keel::compose<Router, Metrics, HttpServer>();
    CHECK(present.getComponent<HttpServer>().findNow() == &present.getComponent<Metrics>());

    // The lookup fails whether or not the optional dependency would be composed.
    std::string error;
    try {
        HttpServer server;  // the lookup in its member initializer throws
    } catch (const keel::Error& e) {
        error = e.what();
    }
    CHECK(std::string_view(error).starts_with("keel: findComponent<"));
    CHECK(error.find("an App didn't construct") != std::string::npos);
}

namespace {
class Never;  // declared, never defined, never composed
class Reporter : public keel::Component<keel::Optional<Never>> {
public:
    bool found() const { return findComponent<Never>() != nullptr; }
};
}  // namespace

TEST(an_optional_dependency_may_be_an_incomplete_type) {
    auto app = keel::compose<Reporter>();
    CHECK(!app.getComponent<Reporter>().found());
}
