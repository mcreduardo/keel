// Must not compile: Cache derives from HealthCheck without declaring it in
// keel::implements<...>, so keel::all<HealthCheck> would silently leave it out.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct Cache : HealthCheck {};
struct HealthEndpoint {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies) {}
};

using Parts = keel::composition<HealthEndpoint, Database, Cache>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
