#include <keel.hpp>

#include "check.hpp"

#include <stdexcept>
#include <string>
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
class Part : public keel::Component<Deps...> {
public:
    Part() {
        trace.push_back(std::string("init ") + Name);
        if (throws == Throws::inInit) throw Failure(std::string("init ") + Name);
    }
    ~Part() override { trace.push_back(std::string("deinit ") + Name); }

private:
    void start() override {
        trace.push_back(std::string("start ") + Name);
        if (throws == Throws::inStart) throw Failure(std::string("start ") + Name);
    }
    void stop() noexcept override { trace.push_back(std::string("stop ") + Name); }
};

using A = Part<'A'>;
using B = Part<'B', Throws::never, A>;
using BadInitC = Part<'C', Throws::inInit, B>;
using BadStartC = Part<'C', Throws::inStart, B>;
using D = Part<'D', Throws::never, BadStartC>;

}  // namespace

static_assert(!std::is_copy_constructible_v<keel::App<A>>);
static_assert(!std::is_move_constructible_v<keel::App<A>>);
static_assert(!std::is_move_assignable_v<keel::App<A>>);

TEST(a_failed_constructor_destroys_the_constructed_ones_and_keeps_its_exception) {
    trace.clear();
    std::string error;
    try {
        auto app = keel::compose<A, B, BadInitC>();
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
        auto app = keel::compose<B, A>();
        CHECK((trace == Strings{"init A", "init B"}));
    }
    CHECK((trace == Strings{"init A", "init B", "deinit B", "deinit A"}));
}

static_assert(std::is_nothrow_destructible_v<keel::App<A>>);
static_assert(noexcept(std::declval<keel::App<A>&>().stop()));

TEST(start_follows_every_constructor_and_stop_runs_in_reverse) {
    trace.clear();
    {
        auto app = keel::compose<B, A>();
        app.start();
        app.stop();
    }
    CHECK((trace == Strings{"init A", "init B", "start A", "start B", "stop B", "stop A", "deinit B", "deinit A"}));
}

TEST(the_destructor_stops_a_started_app_first) {
    trace.clear();
    {
        auto app = keel::compose<A, B>();
        app.start();
    }
    CHECK((trace == Strings{"init A", "init B", "start A", "start B", "stop B", "stop A", "deinit B", "deinit A"}));
}

TEST(stop_twice_does_nothing_the_second_time) {
    trace.clear();
    auto app = keel::compose<A, B>();
    app.start();
    app.stop();
    app.stop();
    CHECK((trace == Strings{"init A", "init B", "start A", "start B", "stop B", "stop A"}));
}

TEST(stop_before_start_does_nothing) {
    trace.clear();
    auto app = keel::compose<A, B>();
    app.stop();
    CHECK((trace == Strings{"init A", "init B"}));
}

TEST(a_failed_start_stops_the_started_ones_and_keeps_its_exception) {
    trace.clear();
    {
        auto app = keel::compose<A, B, BadStartC, D>();
        std::string error;
        try {
            app.start();
        } catch (const Failure& e) {
            error = e.what();
        }
        CHECK(error == "start C");
        // C's start() failed, so C isn't stopped; the components stay constructed.
        CHECK((trace == Strings{"init A", "init B", "init C", "init D", "start A", "start B", "start C", "stop B",
                                "stop A"}));
        app.stop();  // nothing left to do
        CHECK(trace.size() == 9);
    }
    CHECK((trace == Strings{"init A", "init B", "init C", "init D", "start A", "start B", "start C", "stop B",
                            "stop A", "deinit D", "deinit C", "deinit B", "deinit A"}));
}

TEST(start_runs_once) {
    {
        auto app = keel::compose<A, B>();
        app.start();
        CHECK_THROWS(app.start());  // twice
        app.stop();
        CHECK_THROWS(app.start());  // after stop()
    }
    {
        auto app = keel::compose<A, B, BadStartC>();
        CHECK_THROWS(app.start());
        CHECK_THROWS(app.start());  // after a failed start()
    }
}

namespace {
template <class App>
std::string startError(App& app) {
    try {
        app.start();
    } catch (const keel::Error& e) {
        return e.what();
    }
    return "no keel::Error";
}
}  // namespace

TEST(start_misuse_is_a_keel_error_with_a_message) {
    {
        auto app = keel::compose<A>();
        app.start();
        CHECK(startError(app) == "keel: start() can be called only once per App (no restart after stop())");
        app.stop();
        CHECK(startError(app) == "keel: start() can be called only once per App (no restart after stop())");
    }
    {
        auto app = keel::compose<A, B, BadStartC>();
        CHECK_THROWS(app.start());
        CHECK(startError(app) == "keel: start() after a failed start()");
    }
}

namespace {
class Store : public keel::Component<> {
public:
    int value() const { return 42; }
};
class User : public keel::Component<Store> {
public:
    int read() const { return getComponent<Store>().value(); }
};
}  // namespace

namespace {
std::vector<int> seen;

// Uses its dependency from a member initializer, the constructor, every hook and the
// destructor, and records whether that worked.
class Watcher : public keel::Component<Store> {
public:
    Watcher() { seen.push_back(store_.value()); }
    ~Watcher() override { seen.push_back(getComponent<Store>().value()); }

private:
    void start() override { seen.push_back(getComponent<Store>().value()); }
    void stop() noexcept override { seen.push_back(getComponent<Store>().value()); }

    const Store& store_ = getComponent<Store>();
};
}  // namespace

TEST(dependencies_are_reachable_from_member_initializers_hooks_and_the_destructor) {
    seen.clear();
    {
        auto app = keel::compose<Store, Watcher>();
        app.start();
        app.stop();
    }
    CHECK((seen == std::vector<int>{42, 42, 42, 42}));
}

TEST(dependencies_are_reachable_while_started_and_after_stop) {
    auto app = keel::compose<Store, User>();
    CHECK(app.getComponent<User>().read() == 42);
    app.start();
    CHECK(app.getComponent<User>().read() == 42);
    app.stop();
    CHECK(app.getComponent<User>().read() == 42);  // still constructed
}

TEST(a_lookup_from_a_component_an_app_did_not_construct_is_a_keel_error) {
    User user;
    CHECK(user.componentName().empty());
    std::string error;
    try {
        user.read();
    } catch (const keel::Error& e) {
        error = e.what();
    }
    CHECK(error.starts_with("keel: getComponent<"));
    CHECK(error.ends_with("Store>() called on a component that an App didn't construct"));
}

namespace {
// A chain of 100 components, each using the previous one, composed in reverse order:
// the worst case for the compile-time sort.
template <int N>
class Link : public keel::Component<Link<N - 1>> {};
template <>
class Link<0> : public keel::Component<> {};

constexpr int chainLength = 100;

template <std::size_t... Is>
auto reversedChain(std::index_sequence<Is...>) -> keel::App<Link<chainLength - 1 - static_cast<int>(Is)>...>;
using LongChain = decltype(reversedChain(std::make_index_sequence<chainLength>{}));
}  // namespace

TEST(a_long_chain_listed_backwards_composes) {
    LongChain app;
    app.start();
}
