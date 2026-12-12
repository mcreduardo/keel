// Must not compile: keel::all<HealthCheck> needs at least one provider, and none is composed.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database {};
struct HealthEndpoint {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies) {}
};

using Parts = keel::composition<HealthEndpoint, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
