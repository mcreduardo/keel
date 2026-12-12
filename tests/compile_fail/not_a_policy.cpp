// Must not compile: an app's third template argument is an execution policy.
#include <keel.hpp>

struct Logger {};

using Parts = keel::composition<Logger>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts, keel::stages<keel::start_stop>, Logger> app;
}
