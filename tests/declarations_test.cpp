// keel::uses<...> as a constructor's parameter, the keel::component concept, and declarations
// made from outside a class (keel::dependencies<C> and the other traits).
#include <keel.hpp>

#include "check.hpp"

#include <span>
#include <string>
#include <type_traits>
#include <vector>

namespace {

struct Map {
    int size = 3;
};
struct Imu {};
struct Wheel {};
struct Sensor {
    virtual ~Sensor() = default;
    virtual int read() const = 0;
};

class Planner {
public:
    using dependencies = keel::uses<Map, keel::optional<Imu>, keel::all<Sensor>, keel::optional<keel::all<Wheel>>>;
    explicit Planner(dependencies d)
        : map(d.get<Map>()), imu(d.find<Imu>()), sensors(d.all<Sensor>()), wheels(d.all<Wheel>()) {}
    Map& map;
    Imu* imu;
    std::span<Sensor* const> sensors;
    std::span<Wheel* const> wheels;
};

// What each entry is handed over as.
using D = Planner::dependencies;
static_assert(std::is_same_v<decltype(std::declval<D>().get<Map>()), Map&>);
static_assert(std::is_same_v<decltype(std::declval<D>().find<Imu>()), Imu*>);
static_assert(std::is_same_v<decltype(std::declval<D>().all<Sensor>()), std::span<Sensor* const>>);
static_assert(std::is_constructible_v<D, Map&, Imu*, std::span<Sensor* const>, std::span<Wheel* const>>);
static_assert(!std::is_constructible_v<D, Map&>);
static_assert(std::is_nothrow_copy_constructible_v<D>);

struct Fixed : Sensor {
    explicit Fixed(int v) : value(v) {}
    int read() const override { return value; }
    int value;
};

}  // namespace

TEST(a_test_constructs_a_component_from_its_slots_in_order) {
    Map map;
    Imu imu;
    Fixed one(1), two(2);
    Sensor* sensors[] = {&one, &two};
    Planner withImu({map, &imu, sensors, {}});
    CHECK(&withImu.map == &map);
    CHECK(withImu.imu == &imu);
    CHECK(withImu.sensors.size() == 2);
    CHECK(withImu.sensors[1]->read() == 2);
    CHECK(withImu.wheels.empty());
    Planner without({map, nullptr, {}, {}});
    CHECK(without.imu == nullptr);
    CHECK(without.sensors.empty());
}

// ---------------------------------------------------------------------------
// keel::component: what keel can construct on its own terms.

namespace {

struct Plain {};
struct Abstract {
    virtual void f() = 0;
};
struct ThrowingDestructor {
    ~ThrowingDestructor() noexcept(false) {}
};
struct NoDefault {
    explicit NoDefault(int) {}
};
struct WrongParameter {
    using dependencies = keel::uses<Map>;
    explicit WrongParameter(Map&) {}
};
struct WrongKind {
    using dependencies = keel::after<Map>;
};
struct WrongProvides {
    using provides = Sensor;
};
struct WrongLifecycle {
    using lifecycle = keel::start_stop;
};
struct NeedsMissing {  // a component: whether Missing exists is the composition's check
    struct Missing;
    using dependencies = keel::uses<Missing>;
    explicit NeedsMissing(dependencies) {}
};
class Undefined;
struct Vendor {
    Vendor(Map&, Imu*) {}
};
struct VendorWithoutTrait {
    VendorWithoutTrait(Map&, Imu*) {}
};

}  // namespace

template <>
struct keel::dependencies<Vendor> : keel::uses<Map, keel::optional<Imu>> {};

static_assert(keel::component<Plain>);
static_assert(keel::component<Planner>);
static_assert(keel::component<NeedsMissing>);
static_assert(keel::component<Vendor>);
static_assert(!keel::component<VendorWithoutTrait>);
static_assert(!keel::component<Abstract>);
static_assert(!keel::component<ThrowingDestructor>);
static_assert(!keel::component<NoDefault>);
static_assert(!keel::component<WrongParameter>);
static_assert(!keel::component<WrongKind>);
static_assert(!keel::component<WrongProvides>);
static_assert(!keel::component<WrongLifecycle>);
static_assert(!keel::component<Undefined>);
static_assert(!keel::component<int>);
static_assert(!keel::component<Plain&>);
static_assert(!keel::component<const Plain>);
static_assert(!keel::component<keel::bundle<Plain>>);
static_assert(!keel::component<keel::optional<Plain>>);

// ---------------------------------------------------------------------------
// Declarations from outside: for a class that isn't written for keel (a library's).

namespace {

std::vector<std::string> trace;

struct Device : Sensor {
    int read() const override { return 5; }
    void open() { trace.push_back("open Device"); }
    void close() noexcept { trace.push_back("close Device"); }
};
struct Bus {};
class Driver {  // its constructor takes plain parameters
public:
    Driver(Map& map, Imu* imu) : map_(map), imu_(imu) {}
    void start() { trace.push_back("start Driver"); }
    void stop() noexcept { trace.push_back("stop Driver"); }
    const Map& map_;
    Imu* imu_;
};

struct openClose {
    static constexpr std::string_view name = "open_close";
    static void up(auto& c)
        requires requires { c.open(); }
    {
        c.open();
    }
    static void down(auto& c) noexcept
        requires requires { c.close(); }
    {
        c.close();
    }
};

}  // namespace

template <>
struct keel::dependencies<Driver> : keel::uses<Map, keel::optional<Imu>> {};
template <>
struct keel::ordering<Driver> : keel::after<Bus> {};
template <>
struct keel::lifecycle<Driver> : keel::stages<keel::start_stop> {};
template <>
struct keel::provides<Device> : keel::implements<Sensor> {};
template <>
struct keel::lifecycle<Device> : keel::stages<openClose> {};

TEST(declarations_made_from_outside_are_read_like_nested_ones) {
    trace.clear();
    using Parts = keel::composition<Driver, Map, Bus, Device, Planner>;
    {
        keel::app<Parts, keel::stages<openClose, keel::start_stop>> app;
        CHECK(&app.get<Driver>().map_ == &app.get<Map>());
        CHECK(app.get<Driver>().imu_ == nullptr);
        CHECK(&app.get<Sensor>() == static_cast<Sensor*>(&app.get<Device>()));
        CHECK(app.get<Planner>().sensors.size() == 1);
        app.run([] { trace.push_back("run"); });
    }
    CHECK((trace == std::vector<std::string>{"open Device", "start Driver", "run", "stop Driver", "close Device"}));
    constexpr auto order = keel::app<Parts, keel::stages<openClose, keel::start_stop>>::init_order();
    CHECK(order[0] == keel::type_name<Map>());
    CHECK(order[1] == keel::type_name<Bus>());  // keel::ordering<Driver>
    CHECK(order[2] == keel::type_name<Driver>());
}
