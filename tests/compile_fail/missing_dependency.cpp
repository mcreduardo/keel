// Must not compile: Server needs Logger, and Logger is not composed.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
