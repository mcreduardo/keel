// Must not compile: HealthEndpoint comes after every HealthCheck, and Database needs it.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct HealthEndpoint;
struct Database : HealthCheck {
    using dependencies = keel::uses<HealthEndpoint>;
    using provides = keel::implements<HealthCheck>;
    explicit Database(dependencies) {}
};
struct HealthEndpoint {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies) {}
};

using Parts = keel::composition<HealthEndpoint, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
