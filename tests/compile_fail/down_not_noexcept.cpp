// Must not compile: a custom stage whose down may throw.
#include <keel.hpp>

#include <string_view>

struct home {
    static constexpr std::string_view name = "home";
    static void up(auto& c) { c.home(); }
    static void down(auto& c) { c.park(); }
};
struct Arm {
    using lifecycle = keel::stages<home>;
    void home() {}
    void park() {}
};

using Parts = keel::composition<Arm>;
static_assert(!keel::is_valid<Parts, keel::stages<home>>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts, keel::stages<home>> app;
}
