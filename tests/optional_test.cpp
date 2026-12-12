#include <keel.hpp>

#include "check.hpp"

#include <string>
#include <vector>

namespace {

std::vector<std::string> events;

class Metrics {
public:
    Metrics() { events.push_back("init Metrics"); }
    ~Metrics() { events.push_back("deinit Metrics"); }
};

class Router {
public:
    Router() { events.push_back("init Router"); }
};

class HttpServer {
public:
    using dependencies = keel::uses<Router, keel::optional<Metrics>>;
    explicit HttpServer(dependencies d) : metrics_(d.find<Metrics>()) { events.push_back("init HttpServer"); }
    ~HttpServer() {
        // Still usable here: Metrics is destroyed after this component.
        events.push_back(metrics_ != nullptr ? "deinit HttpServer, Metrics found" : "deinit HttpServer");
    }

    Metrics* metrics() const { return metrics_; }

private:
    Metrics* metrics_;
};

}  // namespace

TEST(an_absent_optional_dependency_is_nullptr) {
    events.clear();
    {
        keel::app<keel::composition<Router, HttpServer>> app;
        CHECK(app.get<HttpServer>().metrics() == nullptr);
    }
    CHECK((events == std::vector<std::string>{"init Router", "init HttpServer", "deinit HttpServer"}));
}

TEST(a_composed_optional_dependency_is_found_and_constructed_first) {
    events.clear();
    {
        keel::app<keel::composition<HttpServer, Router, Metrics>> app;  // Metrics listed last
        CHECK(app.get<HttpServer>().metrics() == &app.get<Metrics>());
    }
    // Construction and destruction both follow the optional dependency.
    CHECK((events == std::vector<std::string>{"init Router", "init Metrics", "init HttpServer",
                                              "deinit HttpServer, Metrics found", "deinit Metrics"}));
}

TEST(a_test_passes_nullptr_for_an_optional_dependency) {
    Router router;
    HttpServer without({router, nullptr});
    CHECK(without.metrics() == nullptr);
    Metrics metrics;
    HttpServer with({router, &metrics});
    CHECK(with.metrics() == &metrics);
}

namespace {
class Never;  // declared, never defined, never composed
class Reporter {
public:
    using dependencies = keel::uses<keel::optional<Never>>;
    explicit Reporter(dependencies d) : found_(d.find<Never>() != nullptr) {}
    bool found() const { return found_; }

private:
    bool found_;
};
}  // namespace

TEST(an_optional_dependency_may_be_an_incomplete_type) {
    keel::app<keel::composition<Reporter>> app;
    CHECK(!app.get<Reporter>().found());
}
