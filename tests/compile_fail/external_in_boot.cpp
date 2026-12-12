// Must not compile: keel::external<T> belongs in the composition's top-level list, not in
// keel::boot<...>; a choice reads it from there.
#include <keel.hpp>

struct Args {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Args&) { return select<Fast>(); }
};

using Parts = keel::composition<keel::boot<keel::external<Args>>, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Args args;
    keel::app<Parts> app(args);
}
