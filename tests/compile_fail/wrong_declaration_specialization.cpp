// Must not compile: a specialization of keel::dependencies<C> derives from keel::uses<...>.
#include <keel.hpp>

struct Logger {};
struct Server {
    explicit Server(Logger&) {}
};
template <>
struct keel::dependencies<Server> {
    using type = keel::uses<Logger>;
};

using Parts = keel::composition<Logger, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
