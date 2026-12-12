// Must not compile: RemoteChecks inherits both the keel::implements<HealthCheck> and the
// keel::all<HealthCheck> of AllChecks, so it depends on itself.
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
struct RemoteChecks : AllChecks {
    using AllChecks::AllChecks;
};

using Parts = keel::composition<RemoteChecks, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
