// Must not compile: choose() takes a boot component by non-const reference.
#include <keel.hpp>

struct Flags {};
struct Disk {};
struct Memory {};
struct Storage : keel::choice<Disk, Memory> {
    static selection choose(Flags&) { return select<Disk>(); }
};

using Parts = keel::composition<keel::external<Flags>, Storage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Flags flags;
    keel::app<Parts> app(flags);
}
