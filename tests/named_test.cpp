// keel::named<T, "name">: several instances of one class, each its own type.
#include <keel.hpp>

#include "check.hpp"

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

struct Config {
    std::string portOf(std::string_view instance) const { return instance == "gps" ? "/dev/ttyS0" : "/dev/ttyS1"; }
};

class Uart {
public:
    using dependencies = keel::uses<Config>;
    using lifecycle = keel::stages<keel::start_stop>;
    Uart(dependencies d, std::string_view instance) : name(instance), port(d.get<Config>().portOf(instance)) {}
    void start() { opened.push_back(port); }
    void stop() noexcept {}

    std::string name;
    std::string port;
    static inline std::vector<std::string> opened;
};

using GpsUart = keel::named<Uart, "gps">;
using RadioUart = keel::named<Uart, "radio">;

class Gps {
public:
    using dependencies = keel::uses<GpsUart>;
    explicit Gps(dependencies d) : uart(d.get<GpsUart>()) {}
    Uart& uart;
};

}  // namespace

static_assert(!std::is_same_v<GpsUart, RadioUart>);
static_assert(GpsUart::instance == "gps");
static_assert(keel::component<GpsUart>);
static_assert(std::is_base_of_v<Uart, RadioUart>);

TEST(named_instances_are_distinct_components) {
    Uart::opened.clear();
    keel::app<keel::composition<Gps, RadioUart, GpsUart, Config>> app;
    CHECK(app.get<GpsUart>().name == "gps");
    CHECK(app.get<RadioUart>().name == "radio");
    CHECK(app.get<RadioUart>().port == "/dev/ttyS1");
    CHECK(&app.get<Gps>().uart == &app.get<GpsUart>());
    app.run([] {});
    CHECK((Uart::opened == std::vector<std::string>{"/dev/ttyS1", "/dev/ttyS0"}));
}

TEST(a_named_instance_is_constructed_in_a_test_like_any_component) {
    Config config;
    GpsUart uart(GpsUart::dependencies{config});  // named: GCC 11 finds ({x}) ambiguous
    CHECK(uart.port == "/dev/ttyS0");
}
