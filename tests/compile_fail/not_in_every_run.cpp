// Must not compile: Dashboard requires Uplink, which exists only when UplinkChoice picks it.
// Depend on keel::Optional<Uplink>.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Uplink : public keel::Component<Config> {};
struct UplinkChoice : keel::Choice<Uplink, keel::None> {
    static Pick choose(const Config&) { return pick<Uplink>(); }
};
class Dashboard : public keel::Component<Uplink> {};

static_assert(!keel::isValid<keel::Boot<Config>, Dashboard, UplinkChoice>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Dashboard, UplinkChoice>();
}
