// Must not compile: AllChecks provides HealthCheck and lists keel::all<HealthCheck>, which
// includes AllChecks itself: it depends on itself, whatever the other providers.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct AllChecks : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit AllChecks(dependencies) {}
};

using Parts = keel::composition<AllChecks, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
