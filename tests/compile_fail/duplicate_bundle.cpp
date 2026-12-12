// Must not compile: the Core bundle is listed, and is also inside Http. It is one error,
// not one per component of Core.
#include <keel.hpp>

struct Config {};
struct Logger {
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
};
struct Router {
    using dependencies = keel::uses<Logger>;
    explicit Router(dependencies) {}
};
using Core = keel::bundle<Config, Logger>;
using Http = keel::bundle<Core, Router>;

using Parts = keel::composition<Core, Http>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
