// Must not compile: Logger is listed twice (three times, still one error).
#include <keel.hpp>

struct Logger {};

using Parts = keel::composition<Logger, Logger, Logger>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
