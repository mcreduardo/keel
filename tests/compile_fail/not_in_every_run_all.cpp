// Must not compile: keel::all<HealthCheck> is never empty, and every provider of HealthCheck
// is in an option that may not be picked. Depend on keel::optional<keel::all<HealthCheck>>.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct Config {};
struct DiskCheck : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct NetCheck : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct Checks : keel::choice<DiskCheck, NetCheck, keel::none> {
    static selection choose(const Config&) { return select<DiskCheck>(); }
};
struct HealthEndpoint {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies) {}
};

using Parts = keel::composition<keel::boot<Config>, HealthEndpoint, Checks>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
