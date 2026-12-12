// Builds against the development headers in include/keel/ instead of the generated keel.hpp,
// so that the parts keep compiling on their own (the amalgamate_check test keeps keel.hpp
// in sync with them). Touches each part: declarations, interfaces, collections, externals,
// boot, choices, stages, policies, introspection, run() and keel::named.
#include <keel/keel.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace split {

struct Args {
    bool uplink = false;
};

struct Config {
    using dependencies = keel::uses<Args>;
    explicit Config(dependencies d) : uplink(d.get<Args>().uplink) {}
    bool uplink;
};

struct Sink {
    virtual ~Sink() = default;
    virtual void write(const std::string& line) = 0;
};

class Recorder : public Sink {
public:
    using dependencies = keel::uses<Config>;
    using provides = keel::implements<Sink>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Recorder(dependencies) {}
    void write(const std::string& line) override { lines.push_back(line); }
    void start() { lines.push_back("started"); }
    void stop() noexcept {}
    std::vector<std::string> lines;
};

struct Uplink {
    using dependencies = keel::uses<Config>;
    explicit Uplink(dependencies) {}
};

struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config& config) { return config.uplink ? select<Uplink>() : select<keel::none>(); }
};

struct Check {
    virtual ~Check() = default;
    virtual bool ok() const = 0;
};

class DiskCheck : public Check {
public:
    using dependencies = keel::uses<>;
    using provides = keel::implements<Check>;
    DiskCheck(dependencies, std::string_view instance) : ok_(instance == "disk") {}
    bool ok() const override { return ok_; }

private:
    bool ok_;
};
using Disk = keel::named<DiskCheck, "disk">;

class Service {
public:
    using dependencies = keel::uses<Sink, keel::optional<Uplink>, keel::all<Check>>;
    using ordering = keel::after<Config>;
    explicit Service(dependencies d) : deps_(d) {}
    int serve() {
        int healthy = 0;
        for (const Check* check : deps_.all<Check>()) healthy += check->ok() ? 1 : 0;
        deps_.get<Sink>().write(deps_.find<Uplink>() == nullptr ? "local" : "uplink");
        return healthy;
    }

private:
    dependencies deps_;
};

using Core = keel::bundle<Recorder, Disk>;
using Parts = keel::composition<keel::external<Args>, keel::boot<Config>, Service, UplinkChoice, Core>;
using ServiceApp = keel::app<Parts, keel::stages<keel::start_stop>, keel::own_thread<Recorder>>;
static_assert(keel::is_valid<Parts>);
static_assert(!keel::is_valid<keel::composition<Service>>);
static_assert(keel::require_valid<keel::composition<keel::external<Args>, Config, Core>>);
static_assert(keel::component<Service>);
static_assert(ServiceApp::init_order().back() == keel::type_name<Service>());
static_assert(Parts::result().nodes[0].external);

}  // namespace split

int main() {
    split::Args args;
    split::ServiceApp app(args);
    const int healthy = app.run(&split::Service::serve);
    const bool ok = healthy == 1 &&
                    app.get<split::Recorder>().lines == std::vector<std::string>{"started", "local"} &&
                    !app.timings().empty() && app.to_dot().find("provides split::Sink") != std::string::npos &&
                    keel::run<keel::app<keel::composition<split::Args>>>([] { return 1; }) == 1;
    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
