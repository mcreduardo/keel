// Must not compile: a choice can't be an option of another.
#include <keel.hpp>

struct Config {};
struct Fast {};
struct Small {};
struct Inner : keel::choice<Fast, Small> {
    static selection choose(const Config&);
};
struct Outer : keel::choice<Inner, keel::none> {
    static selection choose(const Config&);
};

using Parts = keel::composition<keel::boot<Config>, Outer>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
