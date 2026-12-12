// Must not compile: FakeClock is a subclass of the component Clock, which doesn't provide
// itself, so keel::all<Clock> would silently leave FakeClock out.
#include <keel.hpp>

struct Clock {};
struct FakeClock : Clock {};
struct Report {
    using dependencies = keel::uses<keel::all<Clock>>;
    explicit Report(dependencies) {}
};

using Parts = keel::composition<Report, Clock, FakeClock>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
