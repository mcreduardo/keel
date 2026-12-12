// Must not compile: run(&Cli::execute) calls execute() on the Cli component, and Cli isn't
// composed.
#include <keel.hpp>

struct Logger {};
struct Cli {
    using dependencies = keel::uses<Logger>;
    explicit Cli(dependencies) {}
    int execute() { return 0; }
};

using Parts = keel::composition<Logger>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Cli::execute);
}
