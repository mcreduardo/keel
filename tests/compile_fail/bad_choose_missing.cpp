// Must not compile: Mode has no `static selection choose(...)`.
#include <keel.hpp>

struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {};

using Parts = keel::composition<Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
