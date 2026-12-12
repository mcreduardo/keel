// Must not compile: keel::optional<keel::optional<Metrics>> could never be found.
#include <keel.hpp>

struct Metrics {};
struct Server {
    using dependencies = keel::uses<keel::optional<keel::optional<Metrics>>>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Metrics, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
