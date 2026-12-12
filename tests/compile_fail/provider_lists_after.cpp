// Must not compile: LateCheck provides HealthCheck, its only provider, and orders after
// HealthCheck: it would come after itself.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct LateCheck : HealthCheck {
    using ordering = keel::after<HealthCheck>;
    using provides = keel::implements<HealthCheck>;
};

using Parts = keel::composition<LateCheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
