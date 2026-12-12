// Must not compile: AnyChecks provides HealthCheck and lists
// keel::optional<keel::all<HealthCheck>>, which includes AnyChecks itself.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct AnyChecks : HealthCheck {
    using dependencies = keel::uses<keel::optional<keel::all<HealthCheck>>>;
    using provides = keel::implements<HealthCheck>;
    explicit AnyChecks(dependencies) {}
};

using Parts = keel::composition<AnyChecks>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
