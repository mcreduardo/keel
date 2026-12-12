// Must not compile: Dashboard requires Uplink, which exists only when UplinkChoice picks it.
// Depend on keel::optional<Uplink>.
#include <keel.hpp>

struct Config {};
struct Uplink {
    using dependencies = keel::uses<Config>;
    explicit Uplink(dependencies) {}
};
struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&) { return select<Uplink>(); }
};
struct Dashboard {
    using dependencies = keel::uses<Uplink>;
    explicit Dashboard(dependencies) {}
};

using Parts = keel::composition<keel::boot<Config>, Dashboard, UplinkChoice>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
