// Must not compile: Fast is an option of Mode and also in the main list, where it is always built.
#include <keel.hpp>

struct Config {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Config&);
};

using Parts = keel::composition<keel::boot<Config>, Mode, Fast>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
