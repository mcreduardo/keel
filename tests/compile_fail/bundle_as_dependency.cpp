// Must not compile: Server orders after the Core bundle. A bundle only groups components for
// a composition; it isn't a dependency.
#include <keel.hpp>

struct Config {};
struct Logger {
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
};
using Core = keel::bundle<Config, Logger>;

struct Server {
    using ordering = keel::after<Core>;
};

using Parts = keel::composition<Core, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
