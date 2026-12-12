// Must not compile: Server uses Logger and also orders after it. The get<Logger>() call is
// fine; the duplicate is the one error.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    using ordering = keel::after<Logger>;
    explicit Server(dependencies d) { d.get<Logger>(); }
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
