// Must not compile: keel::after orders like a dependency, so Worker -> after<Pool> -> Worker
// is a cycle.
#include <keel.hpp>

struct Worker;
struct Pool {
    using dependencies = keel::uses<Worker>;
    explicit Pool(dependencies) {}
};
struct Worker {
    using ordering = keel::after<Pool>;
};

using Parts = keel::composition<Pool, Worker>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
