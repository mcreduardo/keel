// Must not compile: Recorder, an option of one choice, requires Uplink, an option of
// another: one may be picked without the other.
#include <keel.hpp>

struct Config {};
struct Uplink {};
struct Recorder {
    using dependencies = keel::uses<Uplink>;
    explicit Recorder(dependencies) {}
};
struct Uplinks : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&) { return select<Uplink>(); }
};
struct Recorders : keel::choice<Recorder, keel::none> {
    static selection choose(const Config&) { return select<Recorder>(); }
};

using Parts = keel::composition<keel::boot<Config>, Recorders, Uplinks>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
