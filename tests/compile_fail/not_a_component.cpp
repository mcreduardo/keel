// Must not compile: int isn't a class keel can construct.
#include <keel.hpp>

struct Logger {};

using Parts = keel::composition<Logger, int>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
