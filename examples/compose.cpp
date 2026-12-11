// compose: components, declared dependencies, and the composition root.
//
//   Greeter ──> Settings
//      │  └───> Console
//      └ ─ ─ ─> Clock (optional) ──> Console
//
// The compose<...> list can be in any order: keel checks it at compile time and derives
// the init (construction) order from the dependencies. The second composition leaves
// Clock out, which is fine because Greeter declares it keel::Optional.
//
// Build: c++ -std=c++20 -I.. compose.cpp -o compose     (Linux: add -pthread)
// Run:   ./compose Ada

#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <string>

// No dependencies. Receives compose()'s arguments in its constructor.
class Settings : public keel::Component<> {
public:
    Settings(int argc, char** argv) : name_(argc > 1 ? argv[1] : "world") {}
    const std::string& name() const { return name_; }

private:
    std::string name_;
};

class Console : public keel::Component<> {
public:
    Console() { print("[console] init"); }
    ~Console() override { print("[console] deinit"); }
    void print(const std::string& line) const { std::printf("%s\n", line.c_str()); }
};

// Counts the greetings; uses the Console to report.
class Clock : public keel::Component<Console> {
public:
    Clock() { console_.print("[clock] init"); }
    ~Clock() override { console_.print("[clock] deinit"); }  // Console is still up
    int tick() { return ++ticks_; }

private:
    const Console& console_ = getComponent<Console>();
    int ticks_ = 0;
};

// Uses Settings and Console, and Clock if the application has one.
class Greeter : public keel::Component<Settings, Console, keel::Optional<Clock>> {
public:
    Greeter() { console_.print("[greeter] init"); }
    ~Greeter() override { console_.print("[greeter] deinit"); }
    void greet() {
        const std::string tick = clock_ != nullptr ? " (tick " + std::to_string(clock_->tick()) + ")" : "";
        console_.print("hello, " + settings_.name() + tick);
    }

private:
    // Dependencies are usable from the constructor on, member initializers included.
    const Settings& settings_ = getComponent<Settings>();
    const Console& console_ = getComponent<Console>();
    Clock* clock_ = findComponent<Clock>();  // nullptr if Clock isn't composed
};

int main(int argc, char** argv) try {
    std::printf("== with a Clock\n");
    {
        // Any order: Console and Settings are constructed first, Greeter last.
        auto app = keel::compose<Greeter, Clock, Console, Settings>(argc, argv);
        app.getComponent<Greeter>().greet();
        app.getComponent<Greeter>().greet();
    }  // the App's destructor destroys the components, in reverse order

    std::printf("== without a Clock\n");
    {
        auto app = keel::compose<Greeter, Console, Settings>(argc, argv);
        app.getComponent<Greeter>().greet();
    }

    // keel::compose<Greeter, Settings>(argc, argv);  // compile error: MissingDependency<Greeter, Console>
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
