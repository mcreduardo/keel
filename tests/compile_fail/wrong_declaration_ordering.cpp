// Must not compile: `using ordering` takes keel::after<...>, not keel::uses<...>.
#include <keel.hpp>

struct Migrations {};
struct Server {
    using ordering = keel::uses<Migrations>;
};

using Parts = keel::composition<Migrations, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
