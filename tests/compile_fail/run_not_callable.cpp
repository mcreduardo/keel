// Must not compile: run(fn) calls fn with no arguments or with the app, and this one takes
// an int.
#include <keel.hpp>

struct Cli {};

using Parts = keel::composition<Cli>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run([](int) { return 0; });
}
