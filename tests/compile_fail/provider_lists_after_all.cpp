// Must not compile: LateCheck provides HealthCheck and orders after
// keel::all<HealthCheck>, which includes LateCheck itself.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct LateCheck : HealthCheck {
    using ordering = keel::after<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
};

using Parts = keel::composition<Database, LateCheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
