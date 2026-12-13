// Must not compile: a component listed twice, in an app with an external; still one error.
#include <keel.hpp>

struct CliArgs {};
struct Logger {};

using Parts = keel::composition<keel::external<CliArgs>, Logger, Logger>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    CliArgs args;
    keel::app<Parts> app(args);
}
