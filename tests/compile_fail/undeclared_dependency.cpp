// Must not compile: Server uses Logger without listing it in keel::uses<...>.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<>;
    explicit Server(dependencies d) { d.get<Logger>(); }
};

using Parts = keel::composition<Logger, Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
