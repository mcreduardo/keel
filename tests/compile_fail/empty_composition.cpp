// Must not compile: the only bundle is empty, so there is nothing to compose.
#include <keel.hpp>

using Parts = keel::composition<keel::bundle<>>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
