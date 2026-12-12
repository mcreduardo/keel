// Must not compile: Metrics is optional, so Server must use find<Metrics>().
#include <keel.hpp>

struct Metrics {};
struct Server {
    using dependencies = keel::uses<keel::optional<Metrics>>;
    explicit Server(dependencies d) { d.get<Metrics>(); }
};

using Parts = keel::composition<Metrics, Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
