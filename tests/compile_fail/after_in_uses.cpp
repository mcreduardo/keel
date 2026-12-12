// Must not compile: keel::after<Config> goes in `using ordering`, not in keel::uses<...>.
#include <keel.hpp>

struct Config {};
struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger, keel::after<Config>>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Config, Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
