// Must not compile: a choice inside another choice's option; choices don't nest.
#include <keel.hpp>

struct Flags {};
struct Disk {};
struct Memory {};
struct Inner : keel::choice<Disk, Memory> {
    static selection choose(const Flags&) { return select<Disk>(); }
};
struct Outer : keel::choice<keel::bundle<Inner>, keel::none> {
    static selection choose(const Flags&) { return select<keel::none>(); }
};

using Parts = keel::composition<keel::external<Flags>, Outer>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Flags flags;
    keel::app<Parts> app(flags);
}
