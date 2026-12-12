// Must not compile: Server declares no dependencies, so keel default-constructs it, and it
// has no default constructor.
#include <keel.hpp>

struct Server {
    explicit Server(int port) : port(port) {}
    int port;
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
