// Must not compile: keel::optional<const Metrics> could never be found; components are
// matched by their exact type.
#include <keel.hpp>

struct Metrics {};
struct Server {
    using dependencies = keel::uses<keel::optional<const Metrics>>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Metrics, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
