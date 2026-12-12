// Must not compile: keel::testing::up<home> on an app whose lifecycle doesn't have home.
#include <keel.hpp>

#include <string_view>

struct home {
    static constexpr std::string_view name = "home";
    static void up(auto& c) requires requires { c.home(); } { c.home(); }
    static void down(auto& c) noexcept requires requires { c.park(); } { c.park(); }
};
struct Server {};

using Parts = keel::composition<Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    keel::testing::up<home>(app);
}
