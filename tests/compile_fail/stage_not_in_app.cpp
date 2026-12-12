// Must not compile: Arm takes part in the home stage, and the app's lifecycle doesn't have it.
#include <keel.hpp>

#include <string_view>

struct home {
    static constexpr std::string_view name = "home";
    static void up(auto& c) requires requires { c.home(); } { c.home(); }
    static void down(auto& c) noexcept requires requires { c.park(); } { c.park(); }
};
struct Arm {
    using lifecycle = keel::stages<home>;
    void home() {}
    void park() noexcept {}
};

using Parts = keel::composition<Arm>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
