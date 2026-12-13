// Must not compile: a dependency on a choice type; depend on what its options provide.
#include <keel.hpp>

struct Flags {};
struct Disk {};
struct Memory {};
struct Storage : keel::choice<Disk, Memory> {
    static selection choose(const Flags&) { return select<Disk>(); }
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<keel::external<Flags>, Storage, Service>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Flags flags;
    keel::app<Parts> app(flags);
}
