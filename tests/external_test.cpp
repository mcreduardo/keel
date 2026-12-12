// keel::external<T>: objects the caller owns, passed to the app's constructor by reference.
#include <keel.hpp>

#include "check.hpp"

#include <string>
#include <vector>

namespace {

std::vector<std::string> trace;

struct Args {
    std::string mode = "file";
};

// Has keel's declarations and a lifecycle: as an external it is still neither constructed nor staged.
class Clock {
public:
    using lifecycle = keel::stages<keel::start_stop>;
    Clock() { trace.push_back("init Clock"); }
    ~Clock() { trace.push_back("deinit Clock"); }
    void start() { trace.push_back("start Clock"); }
    void stop() noexcept { trace.push_back("stop Clock"); }
    int now() const { return 7; }
};

class Logger {
public:
    using dependencies = keel::uses<Args, Clock>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Logger(dependencies d) : args(d.get<Args>()), clock(d.get<Clock>()) { trace.push_back("init Logger"); }
    ~Logger() { trace.push_back("deinit Logger"); }
    void start() { trace.push_back("start Logger"); }
    void stop() noexcept { trace.push_back("stop Logger"); }
    Args& args;
    Clock& clock;
};

using Parts = keel::composition<Logger, keel::external<Args>, keel::external<Clock>>;
using App = keel::app<Parts>;

static_assert(App::init_order()[0] == keel::type_name<Args>());
static_assert(App::init_order()[1] == keel::type_name<Clock>());
static_assert(App::init_order()[2] == keel::type_name<Logger>());
static_assert(Parts::result().nodes[0].external);
static_assert(!Parts::result().nodes[0].boot);
static_assert(!Parts::result().nodes[2].external);

}  // namespace

TEST(externals_are_the_callers_in_the_order_listed) {
    Args args;
    Clock clock;
    App app(args, clock);
    CHECK(&app.get<Args>() == &args);
    CHECK(app.find<Clock>() == &clock);
    CHECK(&app.get<Logger>().args == &args);
    CHECK(&app.get<Logger>().clock == &clock);
}

TEST(externals_are_not_constructed_destroyed_or_staged) {
    trace.clear();
    {
        Clock clock;
        Args args;
        {
            App app(args, clock);
            app.run([] { trace.push_back("run"); });
        }
        CHECK((trace == std::vector<std::string>{"init Clock", "init Logger", "start Logger", "run", "stop Logger",
                                                 "deinit Logger"}));
    }
    CHECK(trace.back() == "deinit Clock");
}

TEST(keel_run_passes_the_externals) {
    Args args;
    Clock clock;
    CHECK(keel::run<App>([](App& a) { return a.get<Logger>().clock.now(); }, args, clock) == 7);
}

namespace {

struct Exporter {
    virtual ~Exporter() = default;
    virtual std::string name() const = 0;
};
class FileExporter : public Exporter {
public:
    using provides = keel::implements<Exporter>;
    std::string name() const override { return "file"; }
};
class HttpExporter : public Exporter {
public:
    using provides = keel::implements<Exporter>;
    std::string name() const override { return "http"; }
};
struct Export : keel::choice<FileExporter, HttpExporter> {
    static selection choose(const Args& args) {
        return args.mode == "http" ? select<HttpExporter>() : select<FileExporter>();
    }
};

}  // namespace

TEST(a_choice_reads_an_external) {
    using Exporting = keel::app<keel::composition<keel::external<Args>, Export>>;
    Args args{"http"};
    Exporting app(args);
    CHECK(app.get<Exporter>().name() == "http");
    CHECK(app.find<FileExporter>() == nullptr);
}
