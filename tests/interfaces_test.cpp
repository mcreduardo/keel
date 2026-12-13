#include <keel.hpp>

#include "check.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

std::vector<std::string> events;

// Interfaces: plain classes.
struct Storage {
    virtual ~Storage() = default;
    virtual std::string describe() const = 0;
};

struct HealthCheck {
    virtual ~HealthCheck() = default;
    virtual bool healthy() const = 0;
};

struct Labelled {
    virtual ~Labelled() = default;
    int label = 0;
};

// Provides two interfaces. HealthCheck is its last base, so a HealthCheck* to it differs from a
// pointer to the component: lookups must return the subobject.
class DiskStorage : public Labelled, public Storage, public HealthCheck {
public:
    using provides = keel::implements<Storage, HealthCheck>;
    DiskStorage() { events.push_back("init DiskStorage"); }
    ~DiskStorage() override { events.push_back("deinit DiskStorage"); }

    std::string describe() const override { return "disk"; }
    bool healthy() const override { return true; }
};

class MemoryStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
    MemoryStorage() { events.push_back("init MemoryStorage"); }
    std::string describe() const override { return "memory"; }
};

// Depends on whichever Storage is composed.
class Service {
public:
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies d) : storage_(&d.get<Storage>()) {
        events.push_back("init Service, using " + storage_->describe());
    }
    ~Service() {
        // Still usable: the provider is destroyed after this component.
        events.push_back("deinit Service, using " + storage_->describe());
    }

    Storage* storage() const { return storage_; }

private:
    Storage* storage_;
};

class Monitor {
public:
    using dependencies = keel::uses<keel::optional<HealthCheck>>;
    explicit Monitor(dependencies d) : check_(d.find<HealthCheck>()) { events.push_back("init Monitor"); }
    HealthCheck* check() const { return check_; }

private:
    HealthCheck* check_;
};

// Comes after every Storage, of which there may be several.
class Backup {
public:
    using ordering = keel::after<keel::all<Storage>>;
    Backup() { events.push_back("init Backup"); }
    ~Backup() { events.push_back("deinit Backup"); }
};

template <class... Cs>
using App = keel::app<keel::composition<Cs...>>;

}  // namespace

TEST(a_dependency_on_an_interface_gets_its_provider) {
    events.clear();
    {
        App<Service, DiskStorage> app;  // the provider listed last
        Storage& viaInterface = app.get<Storage>();
        CHECK(app.get<Service>().storage() == &viaInterface);
        CHECK(&viaInterface == static_cast<Storage*>(&app.get<DiskStorage>()));
    }
    // The provider is constructed and destroyed like a required dependency.
    CHECK((events == std::vector<std::string>{"init DiskStorage", "init Service, using disk",
                                              "deinit Service, using disk", "deinit DiskStorage"}));
}

TEST(the_composition_picks_the_implementation) {
    App<Service, MemoryStorage> app;
    CHECK(app.get<Service>().storage()->describe() == "memory");
}

TEST(the_app_gets_an_interface_subobject) {
    App<DiskStorage> app;
    HealthCheck& check = app.get<HealthCheck>();
    CHECK(&check == static_cast<HealthCheck*>(&app.get<DiskStorage>()));
    CHECK(static_cast<void*>(&check) != static_cast<void*>(&app.get<DiskStorage>()));
    CHECK(check.healthy());  // though no component refers to HealthCheck
    CHECK(app.find<HealthCheck>() == &check);
}

TEST(an_optional_interface_gets_its_provider_or_nullptr) {
    {
        App<Monitor, DiskStorage> app;
        CHECK(app.get<Monitor>().check() == &app.get<HealthCheck>());
        CHECK(app.get<Monitor>().check() == static_cast<HealthCheck*>(&app.get<DiskStorage>()));
    }
    {
        App<Monitor, MemoryStorage> app;  // provides Storage, not HealthCheck
        CHECK(app.get<Monitor>().check() == nullptr);
    }
}

TEST(after_all_of_an_interface_follows_every_provider) {
    events.clear();
    { App<Backup, MemoryStorage, DiskStorage> app; }
    // Backup is constructed after both providers, and destroyed before them.
    CHECK((events == std::vector<std::string>{"init MemoryStorage", "init DiskStorage", "init Backup",
                                              "deinit Backup", "deinit DiskStorage"}));
}

TEST(several_providers_are_fine_when_nothing_needs_just_one) {
    App<MemoryStorage, DiskStorage> app;
    CHECK(app.get<MemoryStorage>().describe() == "memory");
    CHECK(app.get<DiskStorage>().describe() == "disk");
}

TEST(a_test_hands_a_fake_for_an_interface) {
    struct FakeStorage : Storage {
        std::string describe() const override { return "fake"; }
    } fake;
    events.clear();
    Service service(Service::dependencies{fake});  // named: GCC 11 finds ({x}) ambiguous
    CHECK(service.storage() == &fake);
    CHECK(events.back() == "init Service, using fake");
}

// ---------------------------------------------------------------------------
// run(&I::f): an entry point declared by an interface.

namespace {

struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
    int banner() const { return 7; }  // not virtual: inherited by the provider
};

class Terminal : public Shell {
public:
    using provides = keel::implements<Shell>;
    int serve() override { return 42; }
};

}  // namespace

TEST(run_calls_an_interface_member_on_its_provider) {
    App<Terminal> app;
    CHECK(app.run(&Shell::serve) == 42);
}

TEST(run_calls_an_inherited_member_on_the_provider) {
    // &Terminal::banner is `int (Shell::*)() const`: found through implements<Shell>.
    App<Terminal> app;
    CHECK(app.run(&Terminal::banner) == 7);
}

TEST(keel_run_calls_an_interface_member) {
    CHECK(keel::run<App<Terminal>>(&Shell::serve) == 42);
}

// ---------------------------------------------------------------------------
// Substituting a subclass for a component: the component provides itself.

namespace {

class Clock {
public:
    using provides = keel::implements<Clock>;
    virtual ~Clock() = default;
    virtual int now() const { return 1000; }
};

class FakeClock : public Clock {
public:
    int now() const override { return 1; }
};

class Scheduler {
public:
    using dependencies = keel::uses<Clock, keel::optional<HealthCheck>>;
    explicit Scheduler(dependencies d) : clock_(d.get<Clock>()) {}
    int now() const { return clock_.now(); }

private:
    const Clock& clock_;
};

}  // namespace

TEST(a_component_that_provides_itself_can_be_replaced_by_a_subclass) {
    {
        App<Scheduler, Clock> app;
        CHECK(app.get<Scheduler>().now() == 1000);
    }
    {
        App<Scheduler, FakeClock> app;
        CHECK(app.get<Scheduler>().now() == 1);
        CHECK(&app.get<Clock>() == &app.get<FakeClock>());
    }
}

// ---------------------------------------------------------------------------
// A larger app: 300 components with up to 5 dependencies each, listed backwards. Part<0>
// provides an interface that every other part orders after, and every part provides another
// one, which Census lists with keel::all.

namespace {

struct Node {
    virtual ~Node() = default;
};

struct Counted {
    virtual ~Counted() = default;
    virtual int number() const = 0;
};

constexpr int appSize = 300;

template <int N>
class Part;

// Part<N> uses Part<N-1> ... Part<N-4>, and comes after Node.
template <int N>
struct PartDependencies {
    using type = keel::uses<Part<N - 1>, Part<N - 2>, Part<N - 3>, keel::optional<Part<N - 4>>>;
};
template <>
struct PartDependencies<0> {
    using type = keel::uses<>;
};
template <>
struct PartDependencies<1> {
    using type = keel::uses<Part<0>>;
};
template <>
struct PartDependencies<2> {
    using type = keel::uses<Part<1>, Part<0>>;
};
template <>
struct PartDependencies<3> {
    using type = keel::uses<Part<2>, Part<1>, Part<0>>;
};

template <int N>
class Part : public Node, public Counted {
public:
    using dependencies = typename PartDependencies<N>::type;
    using ordering = std::conditional_t<N == 0, keel::after<>, keel::after<Node>>;
    using provides = std::conditional_t<N == 0, keel::implements<Node, Counted>, keel::implements<Counted>>;
    explicit Part(dependencies) {}
    int number() const override { return N; }
};

class Census {
public:
    using dependencies = keel::uses<keel::all<Counted>>;
    explicit Census(dependencies d) : parts_(d.all<Counted>()) {}
    std::vector<int> numbers() const {
        std::vector<int> out;
        for (const Counted* part : parts_) out.push_back(part->number());
        return out;
    }

private:
    std::span<Counted* const> parts_;
};

template <std::size_t... Is>
auto reversedParts(std::index_sequence<Is...>)
    -> keel::composition<Census, Part<appSize - 1 - static_cast<int>(Is)>...>;
using LargeParts = decltype(reversedParts(std::make_index_sequence<appSize>{}));
using LargeApp = keel::app<LargeParts>;
static_assert(keel::is_valid<LargeParts>);

}  // namespace

TEST(a_large_app_composes) {
    LargeApp app;
    // Every part, in dependency order: Part<N> comes after Part<N-1>.
    std::vector<int> expected;
    for (int n = 0; n < appSize; ++n) expected.push_back(n);
    CHECK(app.get<Census>().numbers() == expected);
    CHECK(app.timings().size() == appSize + 1);  // the constructor of each component
}

TEST(a_large_app_draws_its_graph) {
    LargeApp app;
    const std::string dot = app.to_dot();
    std::size_t edges = 0;
    for (std::size_t at = dot.find(" -> "); at != std::string::npos; at = dot.find(" -> ", at + 1)) ++edges;
    // Part<N> for N >= 4: three required, one optional, after<Node>; Part<1..3>: 2, 3 and 4;
    // Census: one per part.
    CHECK(edges == (appSize - 4) * 5 + 2 + 3 + 4 + appSize);
    CHECK(LargeApp::init_order().size() == appSize + 1);
    CHECK(LargeParts::result().edges.size() == edges);
}
