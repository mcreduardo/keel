// Must not compile: keel::after<Migrations> is ordering only, so Server can't use Migrations.
#include <keel.hpp>

struct Migrations {};
struct Server {
    using dependencies = keel::uses<>;
    using ordering = keel::after<Migrations>;
    explicit Server(dependencies d) { d.find<Migrations>(); }
};

using Parts = keel::composition<Migrations, Server>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
