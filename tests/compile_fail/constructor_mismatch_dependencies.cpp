// Must not compile: Server declares keel::uses<Logger>, and its constructor takes Logger&
// instead of the declaration, `explicit Server(dependencies d)`.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(Logger&) {}
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
