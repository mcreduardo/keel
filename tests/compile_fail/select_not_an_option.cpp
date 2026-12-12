// Must not compile: select<Logger>() names a type that isn't one of Mode's options.
#include <keel.hpp>

struct Config {};
struct Logger {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Config&) { return select<Logger>(); }
};

using Parts = keel::composition<keel::boot<Config>, Mode>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
