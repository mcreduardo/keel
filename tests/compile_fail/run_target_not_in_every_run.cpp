// Must not compile: run(&Uplink::send) calls send() on Uplink, which exists only when
// UplinkChoice picks it.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Uplink : public keel::Component<> {
public:
    int send() { return 0; }
};
struct UplinkChoice : keel::Choice<Uplink, keel::None> {
    static Pick choose(const Config&) { return pick<Uplink>(); }
};

static_assert(keel::isValid<keel::Boot<Config>, UplinkChoice>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, UplinkChoice>();
    return app.run(&Uplink::send);
}
