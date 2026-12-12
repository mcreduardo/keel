// Must not compile: Logger is in keel::boot<...>, but no choose() reads it, directly or
// through its dependencies.
#include <keel.hpp>

struct Config {};
struct Logger {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Config&) { return select<Fast>(); }
};

using Parts = keel::composition<keel::boot<Config, Logger>, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
