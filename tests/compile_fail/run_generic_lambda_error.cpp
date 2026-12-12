// Must not compile: the generic lambda's body is wrong. That is the one error; keel doesn't
// add "not callable".
#include <keel.hpp>

struct Cli {};

using Parts = keel::composition<Cli>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    return keel::run<keel::app<Parts>>([](auto& running) { return running.nope(); });
}
