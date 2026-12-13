// Execution policies: keel::own_thread<...> and keel::parallel.
//
// The tests don't depend on timing. Where a test claims that two things run at the same
// time, they wait for each other (a Gate or a Meeting): run one after the other, they would
// wait forever. Every wait gives up after `patience` and makes the test fail instead of
// hanging (ctest has a timeout too). Each test runs several rounds to shake out races.
#include <keel.hpp>

#include "check.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace async_test {

constexpr auto patience = std::chrono::seconds(5);
constexpr int rounds = 20;

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Opened once; wait() returns false if it isn't opened in time.
class Gate {
public:
    void open() {
        {
            const std::lock_guard lock(mutex_);
            open_ = true;
        }
        changed_.notify_all();
    }
    bool wait() {
        std::unique_lock lock(mutex_);
        return changed_.wait_for(lock, patience, [&] { return open_; });
    }
    void reset() { open_ = false; }  // between rounds, when no thread uses it

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    bool open_ = false;
};

// Like std::latch(parties).arrive_and_wait(), but gives up after `patience`.
class Meeting {
public:
    explicit Meeting(int parties) : parties_(parties) {}
    bool arriveAndWait() {
        std::unique_lock lock(mutex_);
        ++arrived_;
        changed_.notify_all();
        return changed_.wait_for(lock, patience, [&] { return arrived_ >= parties_; });
    }
    void reset() { arrived_ = 0; }

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    int parties_;
    int arrived_ = 0;
};

// What ran, and on which thread, from every thread.
class Journal {
public:
    struct Event {
        std::string text;
        std::thread::id thread;
    };
    void add(std::string text) {
        const std::lock_guard lock(mutex_);
        events_.push_back(Event{std::move(text), std::this_thread::get_id()});
    }
    void clear() {
        const std::lock_guard lock(mutex_);
        events_.clear();
    }
    std::vector<std::string> texts() {
        const std::lock_guard lock(mutex_);
        std::vector<std::string> out;
        for (const Event& e : events_) out.push_back(e.text);
        return out;
    }
    bool has(std::string_view text) { return position(text) != npos; }
    // Where text was logged, or npos.
    std::size_t position(std::string_view text) {
        const std::lock_guard lock(mutex_);
        for (std::size_t i = 0; i < events_.size(); ++i) {
            if (events_[i].text == text) return i;
        }
        return npos;
    }
    std::thread::id thread(std::string_view text) {
        const std::lock_guard lock(mutex_);
        for (const Event& e : events_) {
            if (e.text == text) return e.thread;
        }
        return {};
    }
    bool before(std::string_view first, std::string_view second) {
        const std::size_t a = position(first);
        const std::size_t b = position(second);
        return a != npos && b != npos && a < b;
    }
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

private:
    std::mutex mutex_;
    std::vector<Event> events_;
};

Journal journal;

bool onMainThread(std::string_view text) {
    static const std::thread::id mainThread = std::this_thread::get_id();  // tests run on the main thread
    return journal.thread(text) == mainThread;
}

// Logs "<step> <class name without namespaces>".
void note(std::string_view step, std::string_view name) {
    const std::size_t colons = name.rfind("::");
    if (colons != std::string_view::npos) name.remove_prefix(colons + 2);
    journal.add(std::string(step) + " " + std::string(name));
}

// Logs every step: the constructor as "init", the destructor as "deinit".
template <class Self, class... Es>
class Logged {
public:
    using dependencies = keel::uses<Es...>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Logged(dependencies d) : deps(d) { log("init"); }
    ~Logged() { log("deinit"); }
    void start() { log("start"); }
    void stop() noexcept { log("stop"); }

protected:
    void log(std::string_view step) const { note(step, keel::type_name<Self>()); }
    dependencies deps;
};

bool sameThread(std::string_view a, std::string_view b) { return journal.thread(a) == journal.thread(b); }

template <class Body>
void inRounds(Body body) {
    for (int round = 0; round < rounds; ++round) {
        journal.clear();
        body();
    }
}

template <class Parts, class Policy>
using App = keel::app<Parts, keel::stages<keel::start_stop>, Policy>;

// ---------------------------------------------------------------------------
// Shared by both policies

namespace meet {
Meeting meeting(2);
struct Left : Logged<Left> {
    explicit Left(dependencies d) : Logged(d) {
        if (!meeting.arriveAndWait()) throw Failure("Left waited alone");
    }
};
struct Right : Logged<Right> {
    explicit Right(dependencies d) : Logged(d) {
        if (!meeting.arriveAndWait()) throw Failure("Right waited alone");
    }
};
using Parts = keel::composition<Left, Right>;
}  // namespace meet

namespace visible {
struct Config : Logged<Config> {
    using Logged::Logged;
    int port = 8080;  // not atomic: the scheduler orders the write before the reads
};
struct Database : Logged<Database, Config> {
    using Logged::Logged;
    int port = deps.get<Config>().port;
};
struct Server : Logged<Server, Database> {
    using Logged::Logged;
    int port = deps.get<Database>().port;
    int serve() const { return port; }
};
using Parts = keel::composition<Server, Database, Config>;
}  // namespace visible

namespace starts {
Meeting bothStarting(2);
struct Config : Logged<Config> {
    using Logged::Logged;
};
struct Feed : Logged<Feed, Config> {
    using Logged::Logged;
    void start() {
        log("start");
        if (!bothStarting.arriveAndWait()) throw Failure("Feed started alone");
    }
};
struct Ticker : Logged<Ticker> {
    using Logged::Logged;
    void start() {
        log("start");
        if (!bothStarting.arriveAndWait()) throw Failure("Ticker started alone");
    }
};
struct Gateway : Logged<Gateway, Feed> {
    using Logged::Logged;
};
using Parts = keel::composition<Gateway, Feed, Ticker, Config>;

Gate starterStarted;
struct Broken : Logged<Broken, Config> {
    using Logged::Logged;
    void start() {
        log("start");
        if (!starterStarted.wait()) throw Failure("Starter never started");
        throw Failure("Broken");
    }
};
struct Starter : Logged<Starter, Config> {
    using Logged::Logged;
    void start() {
        log("start");
        starterStarted.open();
    }
};
struct Child : Logged<Child, Broken> {
    using Logged::Logged;
};
using Failing = keel::composition<Config, Broken, Starter, Child>;
}  // namespace starts

namespace failures {
Meeting bothRunning(2);
Gate secondThrew;
// Not Logged: its base class's destructor would log "deinit" as the throw unwinds it.
struct FirstToFail {
    FirstToFail() {
        note("init", "FirstToFail");
        if (!bothRunning.arriveAndWait()) throw Failure("alone");
        // So that SecondToFail most likely fails first in time (it opens the gate just
        // before throwing): a rule "first in time" would then usually, not always, be caught.
        if (!secondThrew.wait()) throw Failure("SecondToFail never threw");
        throw Failure("FirstToFail");
    }
};
struct SecondToFail {
    SecondToFail() {
        note("init", "SecondToFail");
        if (!bothRunning.arriveAndWait()) throw Failure("alone");
        secondThrew.open();
        throw Failure("SecondToFail");
    }
};
using Parts = keel::composition<FirstToFail, SecondToFail>;

void reset() {
    bothRunning.reset();
    secondThrew.reset();
}

template <class AppType>
std::string constructionError() {
    try {
        AppType app;
    } catch (const Failure& e) {
        return e.what();
    }
    return "no exception";
}
}  // namespace failures

}  // namespace async_test

using namespace async_test;

// ---------------------------------------------------------------------------
// keel::own_thread<...>: a listed component's constructor, stages and destructor on a thread of
// its own; the others on the calling thread.

TEST(own_thread_constructors_run_at_the_same_time) {
    inRounds([] {
        meet::meeting.reset();
        {
            // Each constructor waits for the other: one after the other, they would fail.
            App<meet::Parts, keel::own_thread<meet::Left, meet::Right>> app;
            CHECK(!onMainThread("init Left"));
            CHECK(!onMainThread("init Right"));
            CHECK(!sameThread("init Left", "init Right"));
        }
        CHECK(sameThread("init Left", "deinit Left"));
        CHECK(sameThread("init Right", "deinit Right"));
    });
}

TEST(an_own_thread_component_lives_on_one_thread) {
    inRounds([] {
        {
            App<visible::Parts, keel::own_thread<visible::Database>> app;
            CHECK((journal.texts() == std::vector<std::string>{"init Config", "init Database", "init Server"}));
            CHECK(app.get<visible::Database>().port == 8080);
            CHECK(app.get<visible::Server>().port == 8080);
            CHECK(app.run(&visible::Server::serve) == 8080);
        }
        CHECK((journal.texts() == std::vector<std::string>{"init Config", "init Database", "init Server",
                                                           "start Config", "start Database", "start Server",
                                                           "stop Server", "stop Database", "stop Config",
                                                           "deinit Server", "deinit Database", "deinit Config"}));
        CHECK(!onMainThread("init Database"));
        for (const char* step : {"start Database", "stop Database", "deinit Database"}) {
            CHECK(sameThread("init Database", step));
        }
        for (const char* step : {"init Config", "init Server", "start Server", "stop Config", "deinit Server"}) {
            CHECK(onMainThread(step));
        }
    });
}

namespace overtake {
Gate otherDone;
struct Slow : Logged<Slow> {
    explicit Slow(dependencies d) : Logged(d) {
        if (!otherDone.wait()) throw Failure("the calling thread waited for Slow instead of running Other");
    }
};
struct AfterSlow : Logged<AfterSlow, Slow> {
    using Logged::Logged;
};
struct Other : Logged<Other> {
    explicit Other(dependencies d) : Logged(d) { otherDone.open(); }
};
}  // namespace overtake

TEST(the_calling_thread_runs_other_components_meanwhile) {
    inRounds([] {
        overtake::otherDone.reset();
        // Construction order: Slow, AfterSlow, Other. AfterSlow waits for Slow, which waits for Other.
        App<keel::composition<overtake::Slow, overtake::AfterSlow, overtake::Other>, keel::own_thread<overtake::Slow>>
            app;
        CHECK(journal.before("init Other", "init AfterSlow"));
        CHECK(onMainThread("init AfterSlow"));
    });
}

namespace chain {
Gate secondDone;
struct First : Logged<First> {
    using Logged::Logged;
};
struct Second : Logged<Second, First> {
    explicit Second(dependencies d) : Logged(d) { secondDone.open(); }
};
struct Waiter : Logged<Waiter> {
    explicit Waiter(dependencies d) : Logged(d) {
        if (!secondDone.wait()) throw Failure("the chain waited for the calling thread");
    }
};
}  // namespace chain

TEST(a_chain_of_own_threads_does_not_wait_for_the_calling_thread) {
    inRounds([] {
        chain::secondDone.reset();
        // The calling thread is busy in Waiter until Second is done.
        App<keel::composition<chain::First, chain::Second, chain::Waiter>, keel::own_thread<chain::First, chain::Second>>
            app;
        CHECK(journal.before("init First", "init Second"));
        CHECK(!onMainThread("init First"));
        CHECK(!onMainThread("init Second"));
    });
}

namespace edges {
struct Plugin {
    virtual ~Plugin() = default;
};
struct Cache {
    virtual ~Cache() = default;
    virtual std::string_view kind() const = 0;
};
bool redisWanted = false;
bool probeWanted = false;

struct Settings : Logged<Settings> {
    using Logged::Logged;
    bool redis = redisWanted;
    bool probe = probeWanted;
};

struct Redis : Logged<Redis>, Cache {
    using Logged::Logged;
    using provides = keel::implements<Cache>;
    std::string_view kind() const override { return "redis"; }
};
struct Memory : Logged<Memory>, Cache {
    using Logged::Logged;
    using provides = keel::implements<Cache>;
    std::string_view kind() const override { return "memory"; }
};
struct CacheChoice : keel::choice<Redis, Memory> {
    static selection choose(const Settings& settings) {
        journal.add("choose CacheChoice");
        return settings.redis ? select<Redis>() : select<Memory>();
    }
};
struct Repository : Logged<Repository, Cache> {
    using Logged::Logged;
    std::string_view cache = deps.get<Cache>().kind();
};

struct Spell : Logged<Spell>, Plugin {
    using Logged::Logged;
    using provides = keel::implements<Plugin>;
};
struct Grammar : Logged<Grammar>, Plugin {
    using Logged::Logged;
    using provides = keel::implements<Plugin>;
};
struct Menu : Logged<Menu, keel::all<Plugin>> {
    using Logged::Logged;
    std::size_t plugins = deps.all<Plugin>().size();
};
struct Late : Logged<Late> {
    using Logged::Logged;
    using ordering = keel::after<Menu>;
};
struct Draft : Logged<Draft>, Plugin {
    using Logged::Logged;
    using provides = keel::implements<Plugin>;
};
struct DraftChoice : keel::choice<Draft, keel::none> {
    static selection choose(const Settings&) { return select<keel::none>(); }
};

struct Fine : Logged<Fine> {
    using Logged::Logged;
};
struct ThrowingChoice : keel::choice<Fine, keel::none> {
    static selection choose(const Settings&) { throw Failure("choose"); }
};

struct Probe : Logged<Probe> {
    using Logged::Logged;
};
struct ProbeChoice : keel::choice<Probe, keel::none> {
    static selection choose(const Settings& settings) { return settings.probe ? select<Probe>() : select<keel::none>(); }
};
struct Watcher : Logged<Watcher, keel::optional<Probe>> {
    using Logged::Logged;
    Probe* probe = deps.find<Probe>();
};
}  // namespace edges

TEST(own_thread_components_in_boot_and_in_options) {
    using namespace edges;
    using Policy = keel::own_thread<Settings, Repository, Redis, Memory>;
    inRounds([] {
        for (bool redis : {false, true}) {
            journal.clear();
            redisWanted = redis;
            App<keel::composition<keel::boot<Settings>, Repository, CacheChoice>, Policy> app;
            CHECK(app.get<Repository>().cache == (redis ? "redis" : "memory"));
            CHECK(app.get<Cache>().kind() == (redis ? "redis" : "memory"));
            CHECK(!onMainThread("init Settings"));
            CHECK(!onMainThread("init Repository"));
            CHECK(!onMainThread(redis ? "init Redis" : "init Memory"));
            CHECK(journal.before("init Settings", "choose CacheChoice"));
            CHECK(journal.before("choose CacheChoice", redis ? "init Redis" : "init Memory"));
            CHECK(!journal.has(redis ? "init Memory" : "init Redis"));
        }
    });
}

TEST(all_and_after_order_own_thread_components) {
    using namespace edges;
    inRounds([] {
        {
            App<keel::composition<Late, Menu, Spell, Grammar>, keel::own_thread<Menu, Late, Spell>> app;
            CHECK(app.get<Menu>().plugins == 2);
            CHECK(journal.before("init Spell", "init Menu"));
            CHECK(journal.before("init Grammar", "init Menu"));
            CHECK(journal.before("init Menu", "init Late"));
        }
        CHECK(journal.before("deinit Late", "deinit Menu"));
        CHECK(journal.before("deinit Menu", "deinit Spell"));
        CHECK(journal.before("deinit Menu", "deinit Grammar"));
    });
}

TEST(an_own_thread_option_not_picked_is_left_out) {
    using namespace edges;
    inRounds([] {
        for (bool on : {true, false}) {
            journal.clear();
            probeWanted = on;
            {
                App<keel::composition<keel::boot<Settings>, Menu, Spell, Grammar, DraftChoice, Watcher, ProbeChoice>,
                    keel::own_thread<Menu, Draft, Probe>>
                    app;
                CHECK(app.get<Menu>().plugins == 2);
                CHECK(!journal.has("init Draft"));
                CHECK(journal.has("init Probe") == on);
                if (on) CHECK(!onMainThread("init Probe"));
                CHECK((app.get<Watcher>().probe != nullptr) == on);
                CHECK(app.to_dot().find("own thread\\n(not picked)") != std::string::npos);
                app.run([] {});
            }
            CHECK(!journal.has("start Draft"));
            CHECK(journal.has("stop Probe") == on);
        }
    });
}

TEST(a_throwing_choose_rolls_back_an_own_thread_boot) {
    using namespace edges;
    inRounds([] {
        std::string error;
        try {
            App<keel::composition<keel::boot<Settings>, ThrowingChoice>, keel::own_thread<Settings>> app;
        } catch (const Failure& e) {
            error = e.what();
        }
        CHECK(error == "choose");
        CHECK(journal.before("init Settings", "deinit Settings"));
        CHECK(sameThread("init Settings", "deinit Settings"));
        CHECK(!journal.has("init Fine"));
    });
}

namespace failing {
Gate runningStarted;
Gate aboutToThrow;
struct Base : Logged<Base> {
    using Logged::Logged;
};
struct Running : Logged<Running, Base> {
    explicit Running(dependencies d) : Logged(d) {
        runningStarted.open();
        if (!aboutToThrow.wait()) throw Failure("Fails never threw");
        log("init end");
    }
};
// Not Logged: its base class's destructor would log "deinit" as the throw unwinds it.
struct Fails {
    using dependencies = keel::uses<Base>;
    explicit Fails(dependencies) {
        note("init", "Fails");
        if (!runningStarted.wait()) throw Failure("Running never started");
        aboutToThrow.open();
        throw Failure("Fails");
    }
};
struct Dependent : Logged<Dependent, Fails> {
    using Logged::Logged;
};
struct PinnedDependent : Logged<PinnedDependent, Fails> {
    using Logged::Logged;
};

Gate pinnedStarted;
Gate localThrowing;
struct Worker : Logged<Worker> {
    explicit Worker(dependencies d) : Logged(d) {
        pinnedStarted.open();
        if (!localThrowing.wait()) throw Failure("Bad never threw");
        log("init end");
    }
};
struct Bad {
    Bad() {
        note("init", "Bad");
        if (!pinnedStarted.wait()) throw Failure("Worker never started");
        localThrowing.open();
        throw Failure("Bad");
    }
};

void reset() {
    runningStarted.reset();
    aboutToThrow.reset();
    pinnedStarted.reset();
    localThrowing.reset();
    failures::reset();
}
}  // namespace failing

TEST(a_failed_own_thread_constructor_waits_for_the_running_ones_and_destroys_them) {
    using namespace failing;
    inRounds([] {
        reset();
        using FailingApp = App<keel::composition<Base, Running, Fails, Dependent, PinnedDependent>,
                               keel::own_thread<Running, Fails, PinnedDependent>>;
        CHECK(failures::constructionError<FailingApp>() == "Fails");
        // Running was running when Fails threw: the app's constructor waited for it, then destroyed it.
        const std::vector<std::string> texts = journal.texts();
        CHECK(texts.size() == 6);
        CHECK(texts.front() == "init Base");
        CHECK(journal.has("init Running"));
        CHECK(journal.has("init Fails"));
        CHECK(journal.before("init end Running", "deinit Running"));
        CHECK(journal.before("deinit Running", "deinit Base"));
        CHECK(texts.back() == "deinit Base");
        CHECK(!journal.has("init Dependent"));
        CHECK(!journal.has("init PinnedDependent"));
        CHECK(sameThread("init Running", "deinit Running"));
    });
}

TEST(of_several_failed_own_thread_constructors_the_earliest_is_rethrown) {
    inRounds([] {
        failing::reset();
        using FailingApp =
            App<failures::Parts, keel::own_thread<failures::FirstToFail, failures::SecondToFail>>;
        CHECK((failures::constructionError<FailingApp>() == "FirstToFail"));
        CHECK(journal.texts().size() == 2);  // both constructors ran; neither is destroyed
    });
}

TEST(a_failed_local_constructor_waits_for_the_running_own_thread_ones) {
    using namespace failing;
    inRounds([] {
        reset();
        CHECK((failures::constructionError<App<keel::composition<Worker, Bad>, keel::own_thread<Worker>>>() ==
               "Bad"));
        CHECK(journal.before("init end Worker", "deinit Worker"));
        CHECK(sameThread("init Worker", "deinit Worker"));
    });
}

TEST(own_thread_stages_run_at_the_same_time_after_every_constructor) {
    using namespace starts;
    inRounds([] {
        bothStarting.reset();
        {
            App<Parts, keel::own_thread<Feed, Ticker>> app;
            CHECK(!journal.has("start Feed"));
            app.run([] {});
            CHECK(sameThread("init Feed", "start Feed"));
            CHECK(sameThread("init Ticker", "start Ticker"));
            CHECK(onMainThread("start Gateway"));
            CHECK(journal.before("start Feed", "start Gateway"));
        }
        CHECK(journal.before("stop Gateway", "stop Feed"));
        CHECK(journal.before("stop Feed", "stop Config"));
        CHECK(sameThread("init Feed", "stop Feed"));
        CHECK(sameThread("init Feed", "deinit Feed"));
    });
}

TEST(a_failed_own_thread_stage_brings_down_the_started_ones) {
    using namespace starts;
    inRounds([] {
        starterStarted.reset();
        {
            App<Failing, keel::own_thread<Broken, Starter, Child>> app;
            std::string error;
            try {
                app.run([] {});
            } catch (const Failure& e) {
                error = e.what();
            }
            CHECK(error == "Broken");
            CHECK(journal.has("stop Starter"));  // it had started
            CHECK(!journal.has("stop Broken"));
            CHECK(journal.has("stop Config"));
            CHECK(sameThread("init Starter", "stop Starter"));
            CHECK(!journal.has("start Child"));
            CHECK(!journal.has("deinit Config"));  // constructed until the app is destroyed
        }
        CHECK(journal.before("deinit Broken", "deinit Config"));
        CHECK(journal.before("deinit Starter", "deinit Config"));
        CHECK(journal.before("deinit Child", "deinit Broken"));
        CHECK(!journal.has("stop Child"));
    });
}

TEST(timings_record_every_step_of_every_thread) {
    inRounds([] {
        App<visible::Parts, keel::own_thread<visible::Database, visible::Server>> app;
        app.run([] {});
        const auto timings = app.timings();
        CHECK(timings.size() == 9);  // 3 components: constructor, up, down (destructors come later)
        for (keel::step step : {keel::step::construct, keel::step::up, keel::step::down}) {
            CHECK(std::count_if(timings.begin(), timings.end(), [&](const keel::timing& t) { return t.step == step; }) ==
                  3);
        }
        for (const keel::timing& t : timings) CHECK(!t.failed);
    });
}

TEST(keel_run_works_with_own_thread) {
    using ServerApp = App<visible::Parts, keel::own_thread<visible::Server>>;
    inRounds([] {
        CHECK(keel::run<ServerApp>(&visible::Server::serve) == 8080);
        CHECK(keel::run<ServerApp>([](ServerApp& app) { return app.get<visible::Database>().port; }) == 8080);
        CHECK(!onMainThread("init Server"));
        CHECK(!onMainThread("start Server"));
    });
}

TEST(to_dot_marks_own_thread_components) {
    App<visible::Parts, keel::own_thread<visible::Database>> app;
    const std::string dot = app.to_dot();
    CHECK(dot.find("Database\\nown thread\"") != std::string::npos);
    CHECK(dot.find("Config\"") != std::string::npos);
}

TEST(disabled_async_runs_everything_on_the_calling_thread) {
    inRounds([] {
        App<visible::Parts, keel::own_thread<visible::Database>> app(keel::disable_async_for_debugging);
        app.run([] {});
        CHECK(onMainThread("init Database"));
        CHECK(onMainThread("start Database"));
        CHECK((journal.texts() == std::vector<std::string>{"init Config", "init Database", "init Server",
                                                           "start Config", "start Database", "start Server",
                                                           "stop Server", "stop Database", "stop Config"}));
    });
}

// A thread that can't be created (simulated through keel's test hook).
namespace creation {
void noThread() { throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again), "no thread"); }
struct Hook {  // installs the hook for one test, also if it fails
    Hook() { keel::detail::testHooks.beforeThread = &noThread; }
    Hook(const Hook&) = delete;
    Hook& operator=(const Hook&) = delete;
    ~Hook() { keel::detail::testHooks.beforeThread = nullptr; }
};
}  // namespace creation

TEST(a_thread_that_cannot_be_created_fails_construction_and_rolls_back) {
    using namespace edges;
    inRounds([] {
        const creation::Hook hook;
        std::string error;
        using Failing = App<keel::composition<keel::boot<Settings>, Repository, CacheChoice>,
                            keel::own_thread<Repository>>;
        try {
            Failing app;
        } catch (const std::system_error& e) {
            error = e.what();
        }
        CHECK(error.find("no thread") != std::string::npos);
        CHECK((journal.texts() ==
               std::vector<std::string>{"init Settings", "choose CacheChoice", "deinit Settings"}));
    });
}

// ---------------------------------------------------------------------------
// keel::parallel: constructors and up stages of independent components at the same time; down
// stages and destructors in reverse order on the calling thread.

namespace {
// The pool has a helper thread only where the hardware has more than one.
bool pooled() { return std::thread::hardware_concurrency() > 1; }
}  // namespace

TEST(parallel_constructors_run_at_the_same_time) {
    if (!pooled()) return;
    inRounds([] {
        meet::meeting.reset();
        {
            App<meet::Parts, keel::parallel> app;
            CHECK(!sameThread("init Left", "init Right"));
        }
        CHECK(onMainThread("deinit Left"));
        CHECK(onMainThread("deinit Right"));
    });
}

TEST(parallel_up_stages_run_at_the_same_time) {
    using namespace starts;
    if (!pooled()) return;
    inRounds([] {
        bothStarting.reset();
        {
            App<Parts, keel::parallel> app;
            app.run([] {});
            CHECK(!sameThread("start Feed", "start Ticker"));
            CHECK(journal.before("start Feed", "start Gateway"));
            CHECK(journal.before("init Feed", "init Gateway"));
            for (const char* step : {"stop Gateway", "stop Feed", "stop Ticker", "stop Config"}) {
                CHECK(onMainThread(step));
            }
        }
        for (const char* step : {"deinit Gateway", "deinit Feed", "deinit Ticker", "deinit Config"}) {
            CHECK(onMainThread(step));
        }
    });
}

TEST(parallel_keeps_the_dependency_order) {
    inRounds([] {
        {
            App<visible::Parts, keel::parallel> app;
            CHECK(app.get<visible::Server>().port == 8080);
            app.run([] {});
        }
        CHECK((journal.texts() == std::vector<std::string>{"init Config", "init Database", "init Server",
                                                           "start Config", "start Database", "start Server",
                                                           "stop Server", "stop Database", "stop Config",
                                                           "deinit Server", "deinit Database", "deinit Config"}));
    });
}

TEST(of_several_failed_parallel_constructors_the_earliest_is_rethrown) {
    if (!pooled()) return;
    inRounds([] {
        failures::reset();
        CHECK((failures::constructionError<App<failures::Parts, keel::parallel>>() == "FirstToFail"));
        CHECK(journal.texts().size() == 2);
    });
}

TEST(a_failed_parallel_constructor_destroys_the_others_on_the_calling_thread) {
    using namespace failing;
    if (!pooled()) return;
    inRounds([] {
        reset();
        using FailingApp = App<keel::composition<Base, Running, Fails, Dependent>, keel::parallel>;
        CHECK(failures::constructionError<FailingApp>() == "Fails");
        CHECK(journal.before("init end Running", "deinit Running"));
        CHECK(onMainThread("deinit Running"));
        CHECK(journal.texts().back() == "deinit Base");
        CHECK(!journal.has("init Dependent"));
    });
}

TEST(a_failed_parallel_stage_brings_down_the_started_ones) {
    using namespace starts;
    if (!pooled()) return;
    inRounds([] {
        starterStarted.reset();
        App<Failing, keel::parallel> app;
        CHECK_THROWS(app.run([] {}));
        CHECK(journal.has("stop Starter"));
        CHECK(journal.has("stop Config"));
        CHECK(!journal.has("stop Broken"));
        CHECK(!journal.has("start Child"));
    });
}

TEST(a_helper_that_cannot_be_created_leaves_the_work_to_the_calling_thread) {
    inRounds([] {
        const creation::Hook hook;
        {
            App<keel::composition<edges::Spell, edges::Grammar, visible::Config>, keel::parallel> app;
            app.run([] {});
        }
        for (const std::string& text : journal.texts()) CHECK(onMainThread(text));
    });
}

TEST(disabled_async_runs_a_parallel_app_in_order_on_the_calling_thread) {
    inRounds([] {
        {
            App<keel::composition<starts::Config, edges::Spell, visible::Config>, keel::parallel> app(
                keel::disable_async_for_debugging);
            app.run([] {});
        }
        CHECK((journal.texts() == std::vector<std::string>{"init Config", "init Spell", "init Config", "start Config",
                                                           "start Spell", "start Config", "stop Config", "stop Spell",
                                                           "stop Config", "deinit Config", "deinit Spell",
                                                           "deinit Config"}));
        for (const std::string& text : journal.texts()) CHECK(onMainThread(text));
    });
}

namespace {
std::vector<char> callingOrder;
std::mutex callingOrderMutex;
template <char Name, class... Deps>
struct Ordered {
    using dependencies = keel::uses<Deps...>;
    explicit Ordered(dependencies) {
        const std::lock_guard lock(callingOrderMutex);
        callingOrder.push_back(Name);
    }
};
using OrderedA = Ordered<'A'>;
using OrderedB = Ordered<'B'>;
using OrderedP = Ordered<'P', OrderedB>;
}  // namespace

TEST(own_thread_keeps_construction_order_on_the_calling_thread) {
    callingOrder.clear();
    keel::app<keel::composition<OrderedA, OrderedB, OrderedP>, keel::stages<keel::start_stop>, keel::own_thread<OrderedP>>
        app;
    CHECK((callingOrder == std::vector<char>{'A', 'B', 'P'}));
}

TEST(worker_call_waits_for_its_own_task) {
    keel::detail::Worker worker;
    std::atomic<bool> reported{false};
    auto slowTail = [](void* flag) {
        static_cast<std::atomic<bool>*>(flag)->store(true);  // like a step reporting it finished
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    };
    worker.post(slowTail, &reported);
    while (!reported.load()) std::this_thread::yield();
    bool ran = false;
    auto fn = [&ran] { ran = true; };
    worker.call(fn);
    CHECK(ran);
}
