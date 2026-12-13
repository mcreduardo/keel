// Must not compile: Arm takes part in the homing stage, and the app's lifecycle doesn't have it.
#include <keel.hpp>

#include <string_view>

struct homing {
    static constexpr std::string_view name = "homing";
    static void up(auto& c) requires requires { c.home(); } { c.home(); }
    static void down(auto& c) noexcept requires requires { c.park(); } { c.park(); }
};
struct Arm {
    using lifecycle = keel::stages<homing>;
    void home() {}
    void park() noexcept {}
};

using Parts = keel::composition<Arm>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
