// Must not compile: Server lists Logger twice. keel::require_valid reports it, without
// constructing anything.
#include <keel.hpp>

struct Logger {};
struct Server {
    using dependencies = keel::uses<Logger, keel::optional<Logger>>;
    explicit Server(dependencies) {}
};

static_assert(keel::require_valid<keel::composition<Logger, Server>>);

int main() {}
