// Must not compile: keel::own_thread<...> lists Driver, which isn't in the composition.
#include <keel.hpp>

struct Logger {};
struct Driver {};

using Parts = keel::composition<Logger>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts, keel::stages<keel::start_stop>, keel::own_thread<Driver>> app;
}
