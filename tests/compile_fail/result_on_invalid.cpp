// Must not compile: composition<...>::result() on a composition that misses a dependency
// reports the mistake, and only it.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

constexpr auto graph = Parts::result();

int main() {
    return static_cast<int>(graph.nodes.size());
}
