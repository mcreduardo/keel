// Must not compile: HealthCheck and keel::all<HealthCheck> name the same dependency. The
// all() call adds no second error.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct HealthEndpoint {
    using dependencies = keel::uses<HealthCheck, keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies d) { d.all<HealthCheck>(); }
};

using Parts = keel::composition<HealthEndpoint, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
