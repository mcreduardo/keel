// Must not compile: Server lists Logger both as required and as optional.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger, keel::optional<Logger>>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
