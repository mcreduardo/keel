// Must not compile: C provides I and depends on I, which resolves to C itself. The cycle is
// C alone, and Client, which only depends on it, isn't named.
#include <keel.hpp>

struct I {
    virtual ~I() = default;
};
struct C : I {
    using dependencies = keel::uses<I>;
    using provides = keel::implements<I>;
    explicit C(dependencies) {}
};
struct Client {
    using dependencies = keel::uses<C>;
    explicit Client(dependencies) {}
};

using Parts = keel::composition<Client, C>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
