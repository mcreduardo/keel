// Must not compile: Service needs a Clock, and only FakeClock, a subclass of the component
// Clock, is composed. Clock doesn't provide itself, so FakeClock isn't a Clock to keel.
#include <keel.hpp>

struct Clock {};
struct FakeClock : Clock {};
struct Service {
    using dependencies = keel::uses<keel::optional<Clock>>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<Service, FakeClock>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
