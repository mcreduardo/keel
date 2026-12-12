// Must not compile: Local and Remote each provide HealthCheck and list
// keel::all<HealthCheck>: each depends on itself and on the other.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Local : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit Local(dependencies) {}
};
struct Remote : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit Remote(dependencies) {}
};

using Parts = keel::composition<Local, Remote>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
