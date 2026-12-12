// Must not compile: Mode's choose() returns bool, not selection.
#include <keel.hpp>

struct Config {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static bool choose(const Config&) { return true; }
};

using Parts = keel::composition<keel::boot<Config>, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
