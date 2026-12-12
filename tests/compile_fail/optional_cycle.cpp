// Must not compile: a composed optional dependency orders like a required one, so
// Cache -> optional<Store> -> Cache is a cycle.
#include <keel.hpp>

struct Cache;
struct Store {
    using dependencies = keel::uses<Cache>;
    explicit Store(dependencies) {}
};
struct Cache {
    using dependencies = keel::uses<keel::optional<Store>>;
    explicit Cache(dependencies) {}
};

using Parts = keel::composition<Store, Cache>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
