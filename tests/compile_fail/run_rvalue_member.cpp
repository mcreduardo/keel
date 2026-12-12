// Must not compile: run(&Cli::execute) calls execute() on an lvalue Cli, and it is
// &&-qualified.
#include <keel.hpp>

struct Cli {
    int execute() && { return 0; }
};

using Parts = keel::composition<Cli>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Cli::execute) == 0 ? 0 : 1;
}
