// Must not compile: Fast is an option of Mode twice.
#include <keel.hpp>

struct Config {};
struct Fast {};
struct Mode : keel::choice<Fast, Fast> {
    static selection choose(const Config&);
};

using Parts = keel::composition<keel::boot<Config>, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
