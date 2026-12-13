// Stages: start_stop and custom ones, their order, failures, keel::testing and timings.
#include <keel.hpp>

#include "check.hpp"

#include <chrono>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using Strings = std::vector<std::string>;

Strings trace;

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class Throws { never, inInit, inStart };

template <char Name, Throws throws = Throws::never, class... Deps>
class Part {
public:
    using dependencies = keel::uses<Deps...>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit Part(dependencies) {
        trace.push_back(std::string("init ") + Name);
        if (throws == Throws::inInit) throw Failure(std::string("init ") + Name);
    }
    ~Part() { trace.push_back(std::string("deinit ") + Name); }

    void start() {
        trace.push_back(std::string("start ") + Name);
        if (throws == Throws::inStart) throw Failure(std::string("start ") + Name);
    }
    void stop() noexcept { trace.push_back(std::string("stop ") + Name); }
};

using A = Part<'A'>;
using B = Part<'B', Throws::never, A>;
using BadInitC = Part<'C', Throws::inInit, B>;
using BadStartC = Part<'C', Throws::inStart, B>;
using D = Part<'D', Throws::never, BadStartC>;

template <class... Cs>
using App = keel::app<keel::composition<Cs...>>;

}  // namespace

static_assert(!std::is_copy_constructible_v<App<A>>);
static_assert(!std::is_move_constructible_v<App<A>>);
static_assert(!std::is_copy_assignable_v<App<A>>);
static_assert(!std::is_move_assignable_v<App<A>>);
static_assert(std::is_nothrow_destructible_v<App<A>>);

TEST(a_failed_constructor_destroys_the_constructed_ones_and_keeps_its_exception) {
    trace.clear();
    std::string error;
    try {
        App<A, B, BadInitC> app;
    } catch (const Failure& e) {
        error = e.what();
    }
    CHECK(error == "init C");
    // C's constructor didn't finish, so C's destructor doesn't run.
    CHECK((trace == Strings{"init A", "init B", "init C", "deinit B", "deinit A"}));
}

TEST(the_destructor_destroys_in_reverse_order) {
    trace.clear();
    {
        App<B, A> app;
        CHECK((trace == Strings{"init A", "init B"}));
    }
    CHECK((trace == Strings{"init A", "init B", "deinit B", "deinit A"}));
}

TEST(run_starts_after_every_constructor_and_stops_in_reverse) {
    trace.clear();
    {
        App<B, A> app;
        app.run([] { trace.push_back("run"); });
    }
    CHECK((trace ==
           Strings{"init A", "init B", "start A", "start B", "run", "stop B", "stop A", "deinit B", "deinit A"}));
}

TEST(a_failed_start_stops_the_started_ones_and_keeps_its_exception) {
    trace.clear();
    {
        App<A, B, BadStartC, D> app;
        std::string error;
        try {
            app.run([] { trace.push_back("run"); });
        } catch (const Failure& e) {
            error = e.what();
        }
        CHECK(error == "start C");
        // C's start() failed, so C isn't stopped; the components stay constructed.
        CHECK((trace == Strings{"init A", "init B", "init C", "init D", "start A", "start B", "start C", "stop B",
                                "stop A"}));
    }
    CHECK((trace == Strings{"init A", "init B", "init C", "init D", "start A", "start B", "start C", "stop B",
                            "stop A", "deinit D", "deinit C", "deinit B", "deinit A"}));
}

TEST(run_runs_once) {
    {
        App<A, B> app;
        app.run([] {});
        CHECK_THROWS(app.run([] {}));
    }
    {
        App<A, B, BadStartC> app;
        CHECK_THROWS(app.run([] {}));
        bool misuse = false;
        try {
            app.run([] {});  // after a failed run()
        } catch (const keel::error&) {
            misuse = true;
        }
        CHECK(misuse);
    }
}

namespace {
template <class Fn>
std::string keelError(Fn fn) {
    try {
        fn();
    } catch (const keel::error& e) {
        return e.what();
    }
    return "no keel::error";
}
}  // namespace

TEST(run_misuse_is_a_keel_error_with_a_message) {
    App<A> app;
    app.run([] {});
    CHECK(keelError([&] { app.run([] {}); }) == "keel: run() can be called once per app, with no stage up");
}

namespace {
class Store {
public:
    int value() const { return 42; }
};

std::vector<int> seen;

// Uses its dependency from the constructor, every stage and the destructor.
class Watcher {
public:
    using dependencies = keel::uses<Store>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Watcher(dependencies d) : store_(d.get<Store>()) { seen.push_back(store_.value()); }
    ~Watcher() { seen.push_back(store_.value()); }
    void start() { seen.push_back(store_.value()); }
    void stop() noexcept { seen.push_back(store_.value()); }

private:
    const Store& store_;
};
}  // namespace

TEST(dependencies_are_usable_from_the_constructor_stages_and_destructor) {
    seen.clear();
    {
        App<Store, Watcher> app;
        app.run([] {});
    }
    CHECK((seen == std::vector<int>{42, 42, 42, 42}));
}

// ---------------------------------------------------------------------------
// Custom stages: each comes up in the app's order and goes down in reverse; a component takes
// part only in the stages it lists.

namespace {

struct power {
    static constexpr std::string_view name = "power";
    static void up(auto& c)
        requires requires { c.powerOn(); }
    {
        c.powerOn();
    }
    static void down(auto& c) noexcept
        requires requires { c.powerOff(); }
    {
        c.powerOff();
    }
};

struct calibrate {
    static constexpr std::string_view name = "calibrate";
    static void up(auto& c)
        requires requires { c.calibrate(); }
    {
        c.calibrate();
    }
    static void down(auto&) noexcept {}
};

bool failPowerOn = false;

template <char Name, class Lifecycle, class... Deps>
class Device {
public:
    using dependencies = keel::uses<Deps...>;
    using lifecycle = Lifecycle;
    explicit Device(dependencies) {}
    void powerOn() {
        if (failPowerOn && Name == 'Y') throw Failure("power Y");
        trace.push_back(std::string("on ") + Name);
    }
    void powerOff() noexcept { trace.push_back(std::string("off ") + Name); }
    void calibrate() { trace.push_back(std::string("calibrate ") + Name); }
    void start() { trace.push_back(std::string("start ") + Name); }
    void stop() noexcept { trace.push_back(std::string("stop ") + Name); }
};

using X = Device<'X', keel::stages<power, keel::start_stop>>;
using Y = Device<'Y', keel::stages<power, calibrate>, X>;
using Z = Device<'Z', keel::stages<keel::start_stop>, Y>;
using Quiet = Device<'Q', keel::stages<>, X>;  // could do every stage, opts out

using Stages = keel::stages<power, calibrate, keel::start_stop>;
using Rig = keel::app<keel::composition<Z, Quiet, Y, X>, Stages>;

}  // namespace

TEST(stages_come_up_in_the_apps_order_and_go_down_in_reverse) {
    trace.clear();
    failPowerOn = false;
    {
        Rig rig;
        rig.run([] { trace.push_back("run"); });
    }
    CHECK((trace == Strings{"on X", "on Y", "calibrate Y", "start X", "start Z", "run", "stop Z", "stop X",
                            "off Y", "off X"}));
}

TEST(a_failed_stage_brings_down_every_stage_that_is_up) {
    trace.clear();
    failPowerOn = true;
    {
        Rig rig;
        CHECK_THROWS(rig.run([] { trace.push_back("run"); }));
    }
    failPowerOn = false;
    CHECK((trace == Strings{"on X", "off X"}));
}

TEST(the_destructor_brings_down_the_stages_that_are_up) {
    trace.clear();
    {
        Rig rig;
        keel::testing::up<power>(rig);
        keel::testing::up<calibrate>(rig);
    }
    CHECK((trace == Strings{"on X", "on Y", "calibrate Y", "off Y", "off X"}));
}

// ---------------------------------------------------------------------------
// keel::testing: one stage at a time.

TEST(testing_brings_one_stage_up_and_down) {
    trace.clear();
    Rig rig;
    keel::testing::up<power>(rig);
    CHECK((trace == Strings{"on X", "on Y"}));
    keel::testing::up<calibrate>(rig);
    keel::testing::up<keel::start_stop>(rig);
    keel::testing::down<keel::start_stop>(rig);
    CHECK((trace == Strings{"on X", "on Y", "calibrate Y", "start X", "start Z", "stop Z", "stop X"}));
    keel::testing::down<calibrate>(rig);
    keel::testing::down<power>(rig);
    CHECK(trace.back() == "off X");
    keel::testing::up<power>(rig);  // again
    CHECK(trace.back() == "on Y");
}

TEST(testing_needs_the_stack_order) {
    Rig rig;
    CHECK(keelError([&] { keel::testing::up<calibrate>(rig); }).find("isn't the next one") != std::string::npos);
    CHECK(keelError([&] { keel::testing::down<power>(rig); }).find("isn't the last one up") != std::string::npos);
    keel::testing::up<power>(rig);
    CHECK_THROWS(keel::testing::up<power>(rig));
    CHECK_THROWS(keel::testing::up<keel::start_stop>(rig));
    keel::testing::up<calibrate>(rig);
    CHECK_THROWS(keel::testing::down<power>(rig));
    CHECK_THROWS(rig.run([] {}));  // run() needs every stage down
    keel::testing::down<calibrate>(rig);
    keel::testing::down<power>(rig);
}

TEST(a_failed_testing_up_brings_that_stage_down_and_leaves_the_others_up) {
    trace.clear();
    App<A, B, BadStartC, D> app;
    trace.clear();
    CHECK_THROWS(keel::testing::up<keel::start_stop>(app));
    CHECK((trace == Strings{"start A", "start B", "start C", "stop B", "stop A"}));
    // Nothing is up: down is a precondition error, up may be tried again.
    CHECK_THROWS(keel::testing::down<keel::start_stop>(app));
    trace.clear();
    CHECK_THROWS(keel::testing::up<keel::start_stop>(app));
    CHECK((trace == Strings{"start A", "start B", "start C", "stop B", "stop A"}));

    trace.clear();
    failPowerOn = true;
    {
        using PowerY = Device<'Y', keel::stages<power>, X>;
        using TwoStages = keel::app<keel::composition<X, PowerY>, keel::stages<keel::start_stop, power>>;
        TwoStages two;
        keel::testing::up<keel::start_stop>(two);
        CHECK_THROWS(keel::testing::up<power>(two));
        CHECK((trace == Strings{"start X", "on X", "off X"}));
        keel::testing::down<keel::start_stop>(two);  // still up
        CHECK(trace.back() == "stop X");
    }
    failPowerOn = false;
}

// ---------------------------------------------------------------------------
// Lifecycles declared from outside, and classes that take part in nothing.

namespace {
struct Plain {  // not written for keel: its start() is not keel's business
    void start() { trace.push_back("start Plain"); }
    void stop() noexcept { trace.push_back("stop Plain"); }
};
struct Vendor {
    void start() { trace.push_back("start Vendor"); }
    void stop() noexcept { trace.push_back("stop Vendor"); }
};
}  // namespace

template <>
struct keel::lifecycle<Vendor> : keel::stages<keel::start_stop> {};

TEST(a_lifecycle_can_be_declared_from_outside) {
    trace.clear();
    App<Plain, Vendor>().run([] {});
    CHECK((trace == Strings{"start Vendor", "stop Vendor"}));
}

// ---------------------------------------------------------------------------
// Timings: every step of every component, with the stage's name.

namespace {

struct Entry {
    std::string component;
    keel::step step;
    std::string stage;
    bool failed;
    bool operator==(const Entry&) const = default;
};

std::vector<Entry> entries(std::span<const keel::timing> timings) {
    std::vector<Entry> out;
    for (const keel::timing& t : timings) {
        out.push_back(Entry{std::string(t.component), t.step, std::string(t.stage), t.failed});
    }
    return out;
}

class Slow {
public:
    Slow() {
        // Busy-waits on the clock keel measures with, so the recorded duration is at least 1 ms.
        const auto begin = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(1)) {
        }
    }
};

}  // namespace

TEST(timings_record_every_step_in_order) {
    using keel::step;
    const std::string x(keel::type_name<X>()), y(keel::type_name<Y>()), z(keel::type_name<Z>()),
        q(keel::type_name<Quiet>());
    {
        Rig rig;
        CHECK((entries(rig.timings()) == std::vector<Entry>{{x, step::construct, "", false},
                                                            {q, step::construct, "", false},
                                                            {y, step::construct, "", false},
                                                            {z, step::construct, "", false}}));
        rig.run([] {});
        const std::vector<Entry> all = entries(rig.timings());
        CHECK((std::vector<Entry>(all.begin() + 4, all.end()) ==
               std::vector<Entry>{{x, step::up, "power", false},
                                  {y, step::up, "power", false},
                                  {y, step::up, "calibrate", false},
                                  {x, step::up, "start_stop", false},
                                  {z, step::up, "start_stop", false},
                                  {z, step::down, "start_stop", false},
                                  {x, step::down, "start_stop", false},
                                  {y, step::down, "calibrate", false},
                                  {y, step::down, "power", false},
                                  {x, step::down, "power", false}}));
        for (const keel::timing& t : rig.timings()) CHECK(t.duration >= std::chrono::nanoseconds(0));
    }
    App<Slow> slow;
    CHECK(slow.timings().size() == 1);
    CHECK(slow.timings()[0].duration >= std::chrono::milliseconds(1));
}

TEST(a_failed_step_is_recorded_before_the_rollback) {
    using keel::step;
    App<A, B, BadStartC> app;
    CHECK_THROWS(app.run([] {}));
    const std::string a(keel::type_name<A>()), b(keel::type_name<B>()), c(keel::type_name<BadStartC>());
    CHECK((entries(app.timings()) == std::vector<Entry>{{a, step::construct, "", false},
                                                        {b, step::construct, "", false},
                                                        {c, step::construct, "", false},
                                                        {a, step::up, "start_stop", false},
                                                        {b, step::up, "start_stop", false},
                                                        {c, step::up, "start_stop", true},
                                                        {b, step::down, "start_stop", false},
                                                        {a, step::down, "start_stop", false}}));
}

TEST(steps_have_names) {
    CHECK(keel::to_string(keel::step::construct) == "construct");
    CHECK(keel::to_string(keel::step::up) == "up");
    CHECK(keel::to_string(keel::step::down) == "down");
    CHECK(keel::to_string(keel::step::destroy) == "destroy");
}

// ---------------------------------------------------------------------------
// A chain of 100 components, each using the previous one, composed in reverse order: the worst
// case for the compile-time sort.

namespace {
template <int N>
class Link {
public:
    using dependencies = keel::uses<Link<N - 1>>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Link(dependencies) {}
    void start() {}
    void stop() noexcept {}
};
template <>
class Link<0> {};

constexpr int chainLength = 100;

template <std::size_t... Is>
auto reversedChain(std::index_sequence<Is...>)
    -> keel::app<keel::composition<Link<chainLength - 1 - static_cast<int>(Is)>...>>;
using LongChain = decltype(reversedChain(std::make_index_sequence<chainLength>{}));
}  // namespace

TEST(a_long_chain_listed_backwards_composes) {
    LongChain app;
    app.run([] {});
    CHECK(app.timings().size() == chainLength + 2 * (chainLength - 1));
}

namespace {
struct Cycled {
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() noexcept {}
};
using CycledApp = keel::app<keel::composition<Cycled>>;
}  // namespace

TEST(testing_cycles_keep_every_timing) {
    std::size_t steps = 0;
    {
        CycledApp app;
        for (int i = 0; i < 5; ++i) {
            keel::testing::up<keel::start_stop>(app);
            keel::testing::down<keel::start_stop>(app);
        }
        steps = app.timings().size();
    }
    CHECK(steps == 11);  // construct, then 5 ups and 5 downs
}

TEST(testing_up_after_run_throws) {
    CycledApp app;
    app.run([] {});
    CHECK_THROWS(keel::testing::up<keel::start_stop>(app));
}
