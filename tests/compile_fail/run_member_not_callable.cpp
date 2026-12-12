// Must not compile: run(&Cli::execute) calls execute() with no arguments, and it takes one.
#include <keel.hpp>

struct Cli {
    int execute(int verbosity) { return verbosity; }
};

using Parts = keel::composition<Cli>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Cli::execute) + 1;  // the result in an expression adds no error
}
