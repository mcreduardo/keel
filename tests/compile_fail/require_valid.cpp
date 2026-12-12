// Must not compile: a composition guard with keel::require_valid names the mistake.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};

static_assert(keel::require_valid<keel::composition<Server>>);

int main() {}
