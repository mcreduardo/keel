// Must not compile: keel::stages<...> is a declaration, not something to compose.
#include <keel.hpp>

struct Database {};

using Parts = keel::composition<Database, keel::stages<keel::start_stop>>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
