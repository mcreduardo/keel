// Must not compile: AllChecks provides HealthCheck and lists keel::all<HealthCheck>. It is
// an option of a choice, but the cycle is the one error.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct DiskCheck : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct AllChecks : HealthCheck {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    using provides = keel::implements<HealthCheck>;
    explicit AllChecks(dependencies) {}
};
struct Checks : keel::choice<AllChecks, keel::none> {
    static selection choose() { return select<AllChecks>(); }
};

using Parts = keel::composition<Checks, DiskCheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
