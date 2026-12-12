// Must not compile: AllChecks is the only provider of HealthCheck and lists
// keel::all<HealthCheck>: a cycle, not a missing provider.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct AllChecks : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit AllChecks(dependencies) {}
};

using Parts = keel::composition<AllChecks>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
