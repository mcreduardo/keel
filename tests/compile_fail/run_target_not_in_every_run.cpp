// Must not compile: run(&Uplink::send) calls send() on Uplink, which exists only when
// UplinkChoice picks it.
#include <keel.hpp>

struct Config {};
struct Uplink {
    int send() { return 0; }
};
struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&) { return select<Uplink>(); }
};

using Parts = keel::composition<keel::boot<Config>, UplinkChoice>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Uplink::send);
}
