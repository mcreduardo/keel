// Must not compile: Server lists Config& instead of Config.
#include <keel.hpp>

struct Config {};
struct Server {
    using dependencies = keel::uses<Config&>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Config, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
