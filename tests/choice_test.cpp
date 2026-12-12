// keel::boot<...> and keel::choice<...>: boot first, then the choices, then only what was picked.
#include <keel.hpp>

#include "check.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using Strings = std::vector<std::string>;

Strings trace;

struct Args {
    std::string mode;
};

class Config {
public:
    using dependencies = keel::uses<Args>;
    explicit Config(dependencies d) : mode_(d.get<Args>().mode) { trace.push_back("init Config"); }
    ~Config() { trace.push_back("deinit Config"); }
    std::string mode() const { return mode_; }

private:
    std::string mode_;
};

class Exporter {
public:
    virtual ~Exporter() = default;
    virtual std::string name() const = 0;
};

class Tls {
public:
    using dependencies = keel::uses<Config>;
    explicit Tls(dependencies) { trace.push_back("init Tls"); }
    ~Tls() { trace.push_back("deinit Tls"); }
};

class HttpExporter : public Exporter {
public:
    using dependencies = keel::uses<Tls>;
    using provides = keel::implements<Exporter>;
    explicit HttpExporter(dependencies) { trace.push_back("init HttpExporter"); }
    ~HttpExporter() override { trace.push_back("deinit HttpExporter"); }
    std::string name() const override { return "http"; }
};

class FileExporter : public Exporter {
public:
    using dependencies = keel::uses<Config>;
    using provides = keel::implements<Exporter>;
    explicit FileExporter(dependencies d) {
        trace.push_back("init FileExporter");
        if (d.get<Config>().mode() == "file-fails") throw std::runtime_error("disk full");
    }
    ~FileExporter() override { trace.push_back("deinit FileExporter"); }
    std::string name() const override { return "file"; }
};

class Publisher {
public:
    using dependencies = keel::uses<Exporter, keel::optional<Tls>>;
    explicit Publisher(dependencies d) : exporter_(d.get<Exporter>()), tls_(d.find<Tls>()) {
        trace.push_back("init Publisher");
    }
    ~Publisher() { trace.push_back("deinit Publisher"); }
    std::string publish() const { return exporter_.name(); }
    bool tls() const { return tls_ != nullptr; }

private:
    Exporter& exporter_;
    Tls* tls_;
};

using Http = keel::bundle<HttpExporter, Tls>;

struct Export : keel::choice<Http, FileExporter> {
    static selection choose(const Config& config) {
        trace.push_back("choose Export");
        if (config.mode() == "http") return select<Http>();
        if (config.mode().starts_with("file")) return select<FileExporter>();
        throw std::runtime_error("unknown mode '" + config.mode() + "'");
    }
};

using Parts = keel::composition<keel::external<Args>, keel::boot<Config>, Publisher, Export>;
using App = keel::app<Parts>;

static_assert(keel::is_valid<Parts>);
static_assert(App::init_order().size() == 6);  // every component that may exist
static_assert(App::init_order()[0] == keel::type_name<Args>());
static_assert(App::init_order()[1] == keel::type_name<Config>());

template <class Fn>
std::string errorOf(Fn fn) {
    try {
        fn();
    } catch (const std::exception& e) {
        return e.what();
    }
    return "no error";
}

}  // namespace

TEST(boot_comes_up_first_then_only_the_picked_option_is_built) {
    trace.clear();
    {
        Args args{"file"};
        App app(args);
        CHECK(app.get<Publisher>().publish() == "file");
        CHECK(!app.get<Publisher>().tls());
    }
    CHECK((trace == Strings{"init Config", "choose Export", "init FileExporter", "init Publisher",
                            "deinit Publisher", "deinit FileExporter", "deinit Config"}));
}

TEST(an_option_brings_its_own_dependencies) {
    trace.clear();
    {
        Args args{"http"};
        App app(args);
        CHECK(app.get<Publisher>().publish() == "http");
        CHECK(app.get<Publisher>().tls());  // optional<Tls>: built with the Http option
        CHECK(&app.get<Exporter>() == &app.get<HttpExporter>());
    }
    CHECK((trace == Strings{"init Config", "choose Export", "init Tls", "init HttpExporter", "init Publisher",
                            "deinit Publisher", "deinit HttpExporter", "deinit Tls", "deinit Config"}));
}

TEST(a_failing_choose_destroys_boot_and_builds_nothing_else) {
    trace.clear();
    Args args{"ftp"};
    CHECK(errorOf([&] { App app(args); }) == "unknown mode 'ftp'");
    CHECK((trace == Strings{"init Config", "choose Export", "deinit Config"}));
}

TEST(a_failing_constructor_after_the_choice_destroys_both_stages) {
    trace.clear();
    Args args{"file-fails"};
    CHECK(errorOf([&] { App app(args); }) == "disk full");
    CHECK((trace == Strings{"init Config", "choose Export", "init FileExporter", "deinit Config"}));
}

TEST(the_app_finds_what_was_built_and_says_why_not) {
    Args args{"file"};
    App app(args);
    CHECK(app.get<Config>().mode() == "file");
    CHECK(app.get<Exporter>().name() == "file");
    CHECK(app.find<Tls>() == nullptr);
    CHECK(app.find<HttpExporter>() == nullptr);
    CHECK(errorOf([&] { app.get<Tls>(); }).find("wasn't picked") != std::string::npos);
    bool keelError = false;
    try {
        app.get<Tls>();
    } catch (const keel::error&) {
        keelError = true;
    }
    CHECK(keelError);
}

TEST(run_constructs_both_stages) {
    Args args{"http"};
    CHECK(keel::run<App>(&Publisher::publish, args) == "http");
}

TEST(to_dot_marks_boot_options_and_what_was_not_picked) {
    Args args{"file"};
    App app(args);
    const std::string dot = app.to_dot();
    CHECK(dot.find("Config\\nboot") != std::string::npos);
    CHECK(dot.find("Args\\nexternal") != std::string::npos);
    CHECK(dot.find("option of") != std::string::npos);
    CHECK(dot.find("(not picked)") != std::string::npos);
    CHECK(app.timings().size() == 3);  // Config, FileExporter, Publisher
}

// Two independent choices, an empty option, and a component in options of both.
namespace {
class Port {
public:
    Port() { trace.push_back("init Port"); }
};
template <char>
class Device {
public:
    using dependencies = keel::uses<Port>;
    explicit Device(dependencies) {}
};
using Gps = Device<'G'>;
using Radio = Device<'R'>;
class Mocap {};
class Shell {};
class Flight {
public:
    using dependencies = keel::uses<keel::optional<Gps>, keel::optional<Radio>, keel::optional<Shell>>;
    explicit Flight(dependencies d)
        : what_(std::string(d.find<Gps>() ? "gps" : "mocap") + (d.find<Radio>() ? "+radio" : "") +
                (d.find<Shell>() ? "+shell" : "")) {}
    const std::string& what() const { return what_; }

private:
    std::string what_;
};

struct Positioning : keel::choice<keel::bundle<Gps, Port>, Mocap> {
    static selection choose(const Args& args) {
        return args.mode.find("gps") != std::string::npos ? select<keel::bundle<Gps, Port>>() : select<Mocap>();
    }
};
struct Link : keel::choice<keel::bundle<Radio, Port>, keel::none> {
    static selection choose(const Args& args) {
        return args.mode.find("radio") != std::string::npos ? select<keel::bundle<Radio, Port>>()
                                                            : select<keel::none>();
    }
};
struct Debug : keel::choice<Shell, keel::none> {
    static selection choose() { return select<keel::none>(); }  // reads nothing
};

using Drone = keel::app<keel::composition<keel::external<Args>, Flight, Positioning, Link, Debug>>;
}  // namespace

TEST(independent_choices_share_a_component_built_once) {
    for (const auto& [mode, expected, ports] : {std::tuple{"gps radio", "gps+radio", 1}, std::tuple{"gps", "gps", 1},
                                                std::tuple{"mocap radio", "mocap+radio", 1},
                                                std::tuple{"mocap", "mocap", 0}}) {
        trace.clear();
        Args args{mode};
        Drone app(args);
        CHECK(app.get<Flight>().what() == expected);
        int inits = 0;
        for (const std::string& line : trace) inits += line == "init Port" ? 1 : 0;
        CHECK(inits == ports);
    }
}
