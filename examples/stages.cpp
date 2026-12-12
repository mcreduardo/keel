// stages: a stage of your own, next to keel::start_stop.
//
// A pick-and-place cell homes its axes before anything starts, and parks them after
// everything has stopped. Homing is a stage: a struct with a name, up(c) and down(c).
// Components take part by listing it in their lifecycle; the app lists its stages in the
// order they come up. run() brings them up in that order and down in reverse; within a
// stage, a component comes up after what it depends on and goes down before it.
//
//   construct all -> home (Gantry, Gripper) -> start (PickLoop) -> fn
//                 -> stop (PickLoop) -> park (Gripper, Gantry) -> destroy all
//
// Build: c++ -std=c++20 -I.. stages.cpp -o stages     (Linux: add -pthread)
// Run:   ./stages

#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <string_view>

// The stage: home() on the way up, park() on the way down. A component that lists it and
// lacks either is a compile error (CannotDoStage).
struct homing {
    static constexpr std::string_view name = "homing";
    static void up(auto& c)
        requires requires { c.home(); }
    {
        c.home();
    }
    static void down(auto& c) noexcept
        requires requires { c.park(); }
    {
        c.park();
    }
};

class Motors {
public:
    Motors() { std::printf("  power on\n"); }
    ~Motors() { std::printf("  power off\n"); }
};

class Gantry {
public:
    using dependencies = keel::uses<Motors>;
    using lifecycle = keel::stages<homing>;
    explicit Gantry(dependencies) {}

    void home() { std::printf("  home   Gantry (to the limit switches)\n"); }
    void park() noexcept { std::printf("  park   Gantry\n"); }
    void moveTo(int x, int y) { std::printf("  move   Gantry to %d,%d\n", x, y); }
};

// Mounted on the gantry: it homes once the gantry has.
class Gripper {
public:
    using dependencies = keel::uses<Motors>;
    using ordering = keel::after<Gantry>;
    using lifecycle = keel::stages<homing>;
    explicit Gripper(dependencies) {}

    void home() { std::printf("  home   Gripper (open)\n"); }
    void park() noexcept { std::printf("  park   Gripper\n"); }
};

// Takes part in start_stop only: by the time it starts, every axis is homed.
class PickLoop {
public:
    using dependencies = keel::uses<Gantry, Gripper>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit PickLoop(dependencies d) : gantry_(d.get<Gantry>()) {}

    void start() { std::printf("  start  PickLoop\n"); }
    void stop() noexcept { std::printf("  stop   PickLoop\n"); }
    int pick() {
        gantry_.moveTo(120, 40);
        return 0;
    }

private:
    Gantry& gantry_;
};

// The app's stages, in the order they come up.
using Cell = keel::app<keel::composition<PickLoop, Gripper, Gantry, Motors>, keel::stages<homing, keel::start_stop>>;

int main() try {
    std::printf("== run: homing, then start_stop\n");
    {
        Cell cell;
        cell.run(&PickLoop::pick);
    }

    std::printf("== a test of homing alone (keel::testing)\n");
    {
        Cell cell;
        keel::testing::up<homing>(cell);  // nothing starts
        keel::testing::down<homing>(cell);
    }
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
