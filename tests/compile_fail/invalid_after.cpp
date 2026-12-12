// Must not compile: keel::after<keel::optional<Metrics>> could never match a component.
#include <keel.hpp>

struct Metrics {};
struct Server {
    using ordering = keel::after<keel::optional<Metrics>>;
};

using Parts = keel::composition<Metrics, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
