// Must not compile: Clock provides itself and FakeClock inherits that, so with both composed
// there are two Clocks, and the root can't get "the" Clock.
#include <keel.hpp>

struct Clock {
    using provides = keel::implements<Clock>;
};
struct FakeClock : Clock {};

using Parts = keel::composition<Clock, FakeClock>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.get<Clock>();
}
