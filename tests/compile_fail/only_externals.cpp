// Must not compile: a composition of externals only has no component to construct.
#include <keel.hpp>

struct Args {};

using Parts = keel::composition<keel::external<Args>>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Args args;
    keel::app<Parts> app(args);
}
