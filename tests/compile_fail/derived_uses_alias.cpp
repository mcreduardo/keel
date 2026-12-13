// Must not compile: a nested dependencies alias must be keel::uses<...> itself, not a class derived from it.
#include <keel.hpp>

struct Config {};
struct MyUses : keel::uses<Config> {
    using keel::uses<Config>::uses;
};
struct Worker {
    using dependencies = MyUses;
    explicit Worker(dependencies) {}
};

using Parts = keel::composition<Config, Worker>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
