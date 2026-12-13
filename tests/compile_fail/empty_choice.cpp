// Must not compile: a choice with no options.
#include <keel.hpp>

struct Flags {};
struct Config {};
struct Nothing : keel::choice<> {
    static selection choose(const Flags&);
};

using Parts = keel::composition<keel::external<Flags>, Config, Nothing>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Flags flags;
    keel::app<Parts> app(flags);
}
