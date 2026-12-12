// Must not compile: Metrics is required, so Server must use get<Metrics>().
#include <keel.hpp>

struct Metrics {};
struct Server {
    using dependencies = keel::uses<Metrics>;
    explicit Server(dependencies d) { d.find<Metrics>(); }
};

using Parts = keel::composition<Metrics, Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
