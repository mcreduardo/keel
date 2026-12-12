// Must not compile: Settings is declared but not defined at this point.
#include <keel.hpp>

struct Logger {};
struct Settings;

using Parts = keel::composition<Logger, Settings>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
