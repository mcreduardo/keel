// keel::Boot<...> and keel::Choice<...>: boot first, then the choices, then only what was picked.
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

class Args : public keel::Component<> {
public:
    explicit Args(std::string mode) : mode(std::move(mode)) { trace.push_back("init Args"); }
    ~Args() override { trace.push_back("deinit Args"); }
    std::string mode;
};

class Config : public keel::Component<Args> {
public:
    Config() { trace.push_back("init Config"); }
    ~Config() override { trace.push_back("deinit Config"); }
    std::string mode() const { return mode_; }

private:
    std::string mode_ = getComponent<Args>().mode;
};

class Exporter {
public:
    virtual ~Exporter() = default;
    virtual std::string name() const = 0;
};

class Tls : public keel::Component<Config> {
public:
    Tls() { trace.push_back("init Tls"); }
    ~Tls() override { trace.push_back("deinit Tls"); }
};

class HttpExporter : public keel::Component<Tls>, public keel::Provides<Exporter>, public Exporter {
public:
    HttpExporter() { trace.push_back("init HttpExporter"); }
    ~HttpExporter() override { trace.push_back("deinit HttpExporter"); }
    std::string name() const override { return "http"; }
};

class FileExporter : public keel::Component<Config>, public keel::Provides<Exporter>, public Exporter {
public:
    FileExporter() {
        trace.push_back("init FileExporter");
        if (getComponent<Config>().mode() == "file-fails") throw std::runtime_error("disk full");
    }
    ~FileExporter() override { trace.push_back("deinit FileExporter"); }
    std::string name() const override { return "file"; }
};

class Publisher : public keel::Component<Exporter, keel::Optional<Tls>> {
public:
    Publisher() { trace.push_back("init Publisher"); }
    ~Publisher() override { trace.push_back("deinit Publisher"); }
    std::string publish() const { return getComponent<Exporter>().name(); }
    bool tls() const { return findComponent<Tls>() != nullptr; }
};

using Http = keel::Bundle<HttpExporter, Tls>;

struct Export : keel::Choice<Http, FileExporter> {
    static Pick choose(const Config& config) {
        trace.push_back("choose Export");
        if (config.mode() == "http") return pick<Http>();
        if (config.mode().starts_with("file")) return pick<FileExporter>();
        throw std::runtime_error("unknown mode '" + config.mode() + "'");
    }
};

using App = keel::App<keel::Boot<Args, Config>, Publisher, Export>;

static_assert(keel::isValid<keel::Boot<Args, Config>, Publisher, Export>);
static_assert(App::initOrder().size() == 6);  // every component that may exist
static_assert(App::initOrder()[0] == keel::detail::typeName<Args>());
static_assert(App::initOrder()[1] == keel::detail::typeName<Config>());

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
        App app(std::string("file"));
        CHECK(app.getComponent<Publisher>().publish() == "file");
        CHECK(!app.getComponent<Publisher>().tls());
    }
    CHECK((trace == Strings{"init Args", "init Config", "choose Export", "init FileExporter", "init Publisher",
                            "deinit Publisher", "deinit FileExporter", "deinit Config", "deinit Args"}));
}

TEST(an_option_brings_its_own_dependencies) {
    trace.clear();
    {
        App app(std::string("http"));
        CHECK(app.getComponent<Publisher>().publish() == "http");
        CHECK(app.getComponent<Publisher>().tls());  // Optional<Tls>: built with the Http option
        CHECK(&app.getComponent<Exporter>() == &app.getComponent<HttpExporter>());
    }
    CHECK((trace == Strings{"init Args", "init Config", "choose Export", "init Tls", "init HttpExporter",
                            "init Publisher", "deinit Publisher", "deinit HttpExporter", "deinit Tls",
                            "deinit Config", "deinit Args"}));
}

TEST(a_failing_choose_destroys_boot_and_builds_nothing_else) {
    trace.clear();
    CHECK(errorOf([] { App app(std::string("ftp")); }) == "unknown mode 'ftp'");
    CHECK((trace == Strings{"init Args", "init Config", "choose Export", "deinit Config", "deinit Args"}));
}

TEST(a_failing_constructor_after_the_choice_destroys_both_stages) {
    trace.clear();
    CHECK(errorOf([] { App app(std::string("file-fails")); }) == "disk full");
    CHECK((trace == Strings{"init Args", "init Config", "choose Export", "init FileExporter", "deinit Config",
                            "deinit Args"}));
}

TEST(the_root_finds_what_was_built_and_says_why_not) {
    App app(std::string("file"));
    CHECK(app.getComponent<Config>().mode() == "file");
    CHECK(app.getComponent<Exporter>().name() == "file");
    CHECK(app.getComponent<Publisher>().publish() == "file");
    CHECK(errorOf([&] { app.getComponent<Tls>(); }).find("wasn't picked") != std::string::npos);
}

TEST(run_constructs_both_stages) {
    trace.clear();
    CHECK(keel::run<App>(&Publisher::publish, std::string("http")) == "http");
}

TEST(to_dot_marks_boot_options_and_what_was_not_picked) {
    App app(std::string("file"));
    const std::string dot = app.toDot();
    CHECK(dot.find("Config\\nboot") != std::string::npos);
    CHECK(dot.find("option of") != std::string::npos);
    CHECK(dot.find("(not picked)") != std::string::npos);
    CHECK(app.timings().size() == 4);  // Args, Config, FileExporter, Publisher
}

// Two independent choices, an empty option, and a component in options of both.
namespace {
class Port : public keel::Component<> {
public:
    Port() { trace.push_back("init Port"); }
};
class Gps : public keel::Component<Port> {};
class Mocap : public keel::Component<> {};
class Radio : public keel::Component<Port> {};
class Shell : public keel::Component<> {};
class Flight : public keel::Component<keel::Optional<Gps>, keel::Optional<Radio>, keel::Optional<Shell>> {
public:
    std::string what() const {
        return std::string(findComponent<Gps>() ? "gps" : "mocap") + (findComponent<Radio>() ? "+radio" : "") +
               (findComponent<Shell>() ? "+shell" : "");
    }
};

struct Positioning : keel::Choice<keel::Bundle<Gps, Port>, Mocap> {
    static Pick choose(const Args& args) {
        return args.mode.find("gps") != std::string::npos ? pick<keel::Bundle<Gps, Port>>() : pick<Mocap>();
    }
};
struct Link : keel::Choice<keel::Bundle<Radio, Port>, keel::None> {
    static Pick choose(const Args& args) {
        return args.mode.find("radio") != std::string::npos ? pick<keel::Bundle<Radio, Port>>() : pick<keel::None>();
    }
};
struct Debug : keel::Choice<Shell, keel::None> {
    static Pick choose() { return pick<keel::None>(); }  // reads nothing
};

using Drone = keel::App<keel::Boot<Args>, Flight, Positioning, Link, Debug>;
}  // namespace

TEST(independent_choices_share_a_component_built_once) {
    for (const auto& [mode, expected, ports] : {std::tuple{"gps radio", "gps+radio", 1}, std::tuple{"gps", "gps", 1},
                                                std::tuple{"mocap radio", "mocap+radio", 1},
                                                std::tuple{"mocap", "mocap", 0}}) {
        trace.clear();
        Drone app{std::string(mode)};
        CHECK(app.getComponent<Flight>().what() == expected);
        int inits = 0;
        for (const std::string& line : trace) inits += line == "init Port" ? 1 : 0;
        CHECK(inits == ports);
    }
}

// The App's arguments reach the components of the option picked too.
namespace {
class Sink : public keel::Component<> {
public:
    Sink(std::string& out, const std::string& label) { out += label; }
};
class Root : public keel::Component<> {
public:
    Root(std::string&, std::string) {}
};
struct Sinks : keel::Choice<Sink, keel::None> {
    static Pick choose(const Root&) { return pick<Sink>(); }
};
}  // namespace

TEST(components_of_an_option_get_the_app_arguments) {
    std::string out;
    keel::App<keel::Boot<Root>, Sinks> app(out, std::string("an rvalue"));
    CHECK(out == "an rvalue");
}
