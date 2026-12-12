// Must not compile: &Server::serve is a member of the base Loop (`int (Loop::*)()`), and no
// component provides Loop.
#include <keel.hpp>

struct Loop {
    int serve() { return 0; }
};
struct Server : Loop {};

using Parts = keel::composition<Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Server::serve);
}
