// Must not compile: Recorder, an option of one choice, requires Uplink, an option of
// another: one may be picked without the other.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Uplink : public keel::Component<> {};
class Recorder : public keel::Component<Uplink> {};
struct Uplinks : keel::Choice<Uplink, keel::None> {
    static Pick choose(const Config&) { return pick<Uplink>(); }
};
struct Recorders : keel::Choice<Recorder, keel::None> {
    static Pick choose(const Config&) { return pick<Recorder>(); }
};

static_assert(!keel::isValid<keel::Boot<Config>, Recorders, Uplinks>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Recorders, Uplinks>();
}
