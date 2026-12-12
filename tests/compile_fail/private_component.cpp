// Must not compile: Hidden's default constructor is private, so keel can't construct it.
#include <keel.hpp>

class Hidden {
    Hidden() = default;
};

using Parts = keel::composition<Hidden>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
