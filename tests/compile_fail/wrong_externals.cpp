// Must not compile: the app's constructor takes the composition's externals in the order
// listed, and they are passed the other way round.
#include <keel.hpp>

struct Args {};
struct Env {};
struct Cli {
    using dependencies = keel::uses<Args, Env>;
    explicit Cli(dependencies) {}
};

using Parts = keel::composition<keel::external<Args>, keel::external<Env>, Cli>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    Args args;
    Env env;
    keel::app<Parts> app(env, args);
}
