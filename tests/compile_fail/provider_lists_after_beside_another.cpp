// Must not compile: LateCheck provides HealthCheck and orders after HealthCheck, which names
// LateCheck too: a cycle, not an ambiguity, though Database provides it as well.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Database : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct LateCheck : HealthCheck {
    using ordering = keel::after<HealthCheck>;
    using provides = keel::implements<HealthCheck>;
};

using Parts = keel::composition<LateCheck, Database>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
