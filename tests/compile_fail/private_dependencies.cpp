// Must not compile: Server declares its dependencies in the private part of the class, where
// keel can't read them.
#include <keel.hpp>

struct Logger {};
class Server {
    using dependencies = keel::uses<Logger>;

public:
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
