// Must not compile: find<Metrics>() needs keel::optional<Metrics> in keel::uses<...>.
#include <keel.hpp>

struct Metrics {};
struct Server {
    using dependencies = keel::uses<>;
    explicit Server(dependencies d) { d.find<Metrics>(); }
};

using Parts = keel::composition<Metrics, Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
