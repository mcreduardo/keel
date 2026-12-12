// Must not compile: choose() reads Logger, which isn't in keel::boot<...>: the choices are
// made before anything outside it is built.
#include <keel.hpp>

struct Config {};
struct Logger {};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Config&, const Logger&) { return select<Fast>(); }
};

using Parts = keel::composition<keel::boot<Config>, Logger, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
