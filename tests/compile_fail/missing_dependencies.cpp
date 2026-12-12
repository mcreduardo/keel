// Must not compile: two components each miss a dependency. Both are reported, one error each.
#include <keel.hpp>

struct Logger {};
struct Config {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};
struct Exporter {
    using dependencies = keel::uses<Config>;
    explicit Exporter(dependencies) {}
};

using Parts = keel::composition<Server, Exporter>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
