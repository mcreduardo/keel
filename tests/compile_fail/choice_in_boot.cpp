// Must not compile: a choice listed in keel::boot<...>; choices are made after boot.
#include <keel.hpp>

struct Flags {};
struct Disk {};
struct Memory {};
struct Storage : keel::choice<Disk, Memory> {
    static selection choose(const Flags&) { return select<Disk>(); }
};

using Parts = keel::composition<keel::external<Flags>, keel::boot<Storage>>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Flags flags;
    keel::app<Parts> app(flags);
}
