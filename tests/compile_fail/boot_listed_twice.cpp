// Must not compile: keel::boot<...> is listed twice; list every boot component in one.
#include <keel.hpp>

struct Config {};
struct Probe {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Config&, const Probe&) { return select<Fast>(); }
};

using Parts = keel::composition<keel::boot<Config>, keel::boot<Probe>, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
