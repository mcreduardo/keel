// Must not compile: Server is written for keel and has start() and stop(), but declares no
// lifecycle, so keel would never call them.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
    void start() {}
    void stop() noexcept {}
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
