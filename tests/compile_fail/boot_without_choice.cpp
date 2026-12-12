// Must not compile: keel::boot<...> without a choice; nothing reads Config before the rest.
#include <keel.hpp>

struct Config {};
struct Server {
    using dependencies = keel::uses<Config>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<keel::boot<Config>, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
