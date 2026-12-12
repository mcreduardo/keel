// Must not compile: `using dependencies` takes keel::uses<...>, not keel::after<...>.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::after<Logger>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
