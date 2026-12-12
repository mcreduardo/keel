// Must not compile: a nested bundle contains int, which isn't a component.
#include <keel.hpp>

struct Logger {};

using Core = keel::bundle<Logger, keel::bundle<int>>;

using Parts = keel::composition<Core>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
