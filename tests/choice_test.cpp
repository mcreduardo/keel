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
    explicit Args(std::string mode) : mode(std::move(mode)) { trace.push_back("+Args"); }
    ~Args() override { trace.push_back("-Args"); }
    std::string mode;

private:
    void init() override { trace.push_back("init Args"); }
    void deinit() noexcept override { trace.push_back("deinit Args"); }
};

class Config : public keel::Component<Args> {
public:
    Config() { trace.push_back("+Config"); }
    ~Config() override { trace.push_back("-Config"); }
    std::string mode() const { return mode_; }

private:
    void init() override {
        mode_ = getComponent<Args>().mode;
        trace.push_back("init Config");
    }
    void deinit() noexcept override { trace.push_back("deinit Config"); }
    std::string mode_;
};

class Exporter {
public:
    virtual ~Exporter() = default;
    virtual std::string name() const = 0;
};

class Tls : public keel::Component<Config> {
public:
    Tls() { trace.push_back("+Tls"); }
    ~Tls() override { trace.push_back("-Tls"); }

private:
    void init() override { trace.push_back("init Tls"); }
    void deinit() noexcept override { trace.push_back("deinit Tls"); }
};

class HttpExporter : public keel::Component<Tls>, public keel::Provides<Exporter>, public Exporter {
public:
    HttpExporter() { trace.push_back("+HttpExporter"); }
    ~HttpExporter() override { trace.push_back("-HttpExporter"); }
    std::string name() const override { return "http"; }

private:
    void init() override { trace.push_back("init HttpExporter"); }
    void deinit() noexcept override { trace.push_back("deinit HttpExporter"); }
};

class FileExporter : public keel::Component<Config>, public keel::Provides<Exporter>, public Exporter {
public:
    FileExporter() { trace.push_back("+FileExporter"); }
    ~FileExporter() override { trace.push_back("-FileExporter"); }
    std::string name() const override { return "file"; }

private:
    void init() override {
        trace.push_back("init FileExporter");
        if (getComponent<Config>().mode() == "file-fails") throw std::runtime_error("disk full");
    }
    void deinit() noexcept override { trace.push_back("deinit FileExporter"); }
};

class Publisher : public keel::Component<Exporter, keel::Optional<Tls>> {
public:
    Publisher() { trace.push_back("+Publisher"); }
    ~Publisher() override { trace.push_back("-Publisher"); }
    std::string publish() const { return getComponent<Exporter>().name(); }
    bool tls() const { return findComponent<Tls>() != nullptr; }

private:
    void init() override { trace.push_back("init Publisher"); }
    void deinit() noexcept override { trace.push_back("deinit Publisher"); }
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
        CHECK((trace == Strings{"+Args", "+Config"}));  // only keel::Boot<...> so far
        app.init();
        CHECK(app.getComponent<Publisher>().publish() == "file");
        CHECK(!app.getComponent<Publisher>().tls());
        app.deinit();
    }
    CHECK((trace == Strings{"+Args", "+Config", "init Args", "init Config", "choose Export", "+FileExporter",
                            "+Publisher", "init FileExporter", "init Publisher", "deinit Publisher",
                            "deinit FileExporter", "deinit Config", "deinit Args", "-Publisher", "-FileExporter",
                            "-Config", "-Args"}));
}

TEST(an_option_brings_its_own_dependencies) {
    trace.clear();
    {
        App app(std::string("http"));
        app.init();
        CHECK(app.getComponent<Publisher>().publish() == "http");
        CHECK(app.getComponent<Publisher>().tls());  // Optional<Tls>: built with the Http option
        CHECK(&app.getComponent<Exporter>() == &app.getComponent<HttpExporter>());
    }
    CHECK((trace == Strings{"+Args", "+Config", "init Args", "init Config", "choose Export", "+Tls",
                            "+HttpExporter", "+Publisher", "init Tls", "init HttpExporter", "init Publisher",
                            "deinit Publisher", "deinit HttpExporter", "deinit Tls", "deinit Config", "deinit Args",
                            "-Publisher", "-HttpExporter", "-Tls", "-Config", "-Args"}));
}

TEST(a_failing_choose_rolls_back_boot_and_builds_nothing_else) {
    trace.clear();
    {
        App app(std::string("ftp"));
        CHECK(errorOf([&] { app.init(); }) == "unknown mode 'ftp'");
    }
    CHECK((trace == Strings{"+Args", "+Config", "init Args", "init Config", "choose Export", "deinit Config",
                            "deinit Args", "-Config", "-Args"}));
}

TEST(a_failing_init_after_the_choice_rolls_back_both_stages) {
    trace.clear();
    {
        App app(std::string("file-fails"));
        CHECK(errorOf([&] { app.init(); }) == "disk full");
    }
    CHECK((trace == Strings{"+Args", "+Config", "init Args", "init Config", "choose Export", "+FileExporter",
                            "+Publisher", "init FileExporter", "deinit Config", "deinit Args", "-Publisher",
                            "-FileExporter", "-Config", "-Args"}));
}

TEST(the_root_finds_what_was_built_and_says_why_not) {
    App app(std::string("file"));
    CHECK(app.getComponent<Config>().mode().empty());  // boot is built: configurable before init()
    CHECK(errorOf([&] { app.getComponent<Publisher>(); }).find("call it after init()") != std::string::npos);
    CHECK(errorOf([&] { app.getComponent<Exporter>(); }).find("call it after init()") != std::string::npos);
    app.init();
    CHECK(app.getComponent<Exporter>().name() == "file");
    CHECK(errorOf([&] { app.getComponent<Tls>(); }).find("wasn't picked") != std::string::npos);
}

TEST(run_initializes_both_stages) {
    trace.clear();
    CHECK(keel::run<App>(&Publisher::publish, std::string("http")) == "http");
}

TEST(to_dot_marks_boot_options_and_what_was_not_picked) {
    App app(std::string("file"));
    const std::string before = app.toDot();
    CHECK(before.find("Config\\nboot") != std::string::npos);
    CHECK(before.find("option of") != std::string::npos);
    CHECK(before.find("not picked") == std::string::npos);
    app.init();
    const std::string after = app.toDot();
    CHECK(after.find("(not picked)") != std::string::npos);
    CHECK(app.timings().size() == 4);  // Args, Config, FileExporter, Publisher
}

// Two independent choices, an empty option, and a component in options of both.
namespace {
class Port : public keel::Component<> {
    void init() override { trace.push_back("init Port"); }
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
        app.init();
        CHECK(app.getComponent<Flight>().what() == expected);
        int inits = 0;
        for (const std::string& line : trace) inits += line == "init Port" ? 1 : 0;
        CHECK(inits == ports);
    }
}

// Arguments are kept for the components built in init(): lvalues by reference, rvalues by value.
namespace {
class Sink : public keel::Component<> {
public:
    Sink(std::string& out, std::string label) : out_(out), label_(std::move(label)) {}

private:
    void init() override { out_ += label_; }
    std::string& out_;
    std::string label_;
};
class Root : public keel::Component<> {
public:
    Root(std::string&, std::string) {}
};
struct Sinks : keel::Choice<Sink, keel::None> {
    static Pick choose(const Root&) { return pick<Sink>(); }
};
}  // namespace

TEST(late_components_get_the_app_arguments) {
    std::string out;
    keel::App<keel::Boot<Root>, Sinks> app(out, std::string("rvalue, kept by value"));
    app.init();
    CHECK(out == "rvalue, kept by value");
}
