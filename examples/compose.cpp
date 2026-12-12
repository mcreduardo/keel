// compose: components, declared dependencies, and the composition root.
//
//   Greeter ──> Settings (external)
//      │  └───> Console
//      └ ─ ─ ─> Clock (optional) ──> Console
//
// A component is a plain class. It declares what it uses, `using dependencies =
// keel::uses<...>`, and its constructor takes that declaration. The composition can be in
// any order: keel checks it at compile time and derives the construction order from the
// dependencies. The second app leaves Clock out, which is fine because Greeter declares it
// keel::optional.
//
// Build: c++ -std=c++20 -I.. compose.cpp -o compose     (Linux: add -pthread)
// Run:   ./compose Ada

#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <string>

// Made by main() from the command line and passed to the app: a keel::external.
class Settings {
public:
    Settings(int argc, char** argv) : name_(argc > 1 ? argv[1] : "world") {}
    const std::string& name() const { return name_; }

private:
    std::string name_;
};

// No dependencies: default-constructed.
class Console {
public:
    Console() { print("[console] init"); }
    ~Console() { print("[console] deinit"); }
    void print(const std::string& line) const { std::printf("%s\n", line.c_str()); }
};

// Counts the greetings; uses the Console to report.
class Clock {
public:
    using dependencies = keel::uses<Console>;
    explicit Clock(dependencies d) : console_(d.get<Console>()) { console_.print("[clock] init"); }
    ~Clock() { console_.print("[clock] deinit"); }  // Console is still there
    int tick() { return ++ticks_; }

private:
    const Console& console_;
    int ticks_ = 0;
};

// Uses Settings and Console, and Clock if the application has one.
class Greeter {
public:
    using dependencies = keel::uses<Settings, Console, keel::optional<Clock>>;
    explicit Greeter(dependencies d)
        : settings_(d.get<Settings>()), console_(d.get<Console>()), clock_(d.find<Clock>()) {
        console_.print("[greeter] init");
    }
    ~Greeter() { console_.print("[greeter] deinit"); }

    void greet() {
        const std::string tick = clock_ != nullptr ? " (tick " + std::to_string(clock_->tick()) + ")" : "";
        console_.print("hello, " + settings_.name() + tick);
    }

private:
    const Settings& settings_;
    const Console& console_;
    Clock* clock_;  // nullptr if Clock isn't composed
};

// Any order: Console is constructed first, Greeter last.
using WithClock = keel::app<keel::composition<keel::external<Settings>, Greeter, Clock, Console>>;
using WithoutClock = keel::app<keel::composition<keel::external<Settings>, Greeter, Console>>;

// keel::app<keel::composition<keel::external<Settings>, Greeter>>
//   compile error: MissingDependency<Greeter, Console>

int main(int argc, char** argv) try {
    Settings settings(argc, argv);

    std::printf("== with a Clock\n");
    {
        WithClock app(settings);  // constructs every component
        app.get<Greeter>().greet();
        app.get<Greeter>().greet();
    }  // the app's destructor destroys the components, in reverse order

    std::printf("== without a Clock\n");
    {
        WithoutClock app(settings);
        app.get<Greeter>().greet();
    }
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
