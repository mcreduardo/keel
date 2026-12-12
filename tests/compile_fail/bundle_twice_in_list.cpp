// Must not compile: Server lists the Core bundle twice (in keel::uses<...> and in
// keel::after<...>). One mistake about one type: one InvalidDependency, for the first entry.
#include <keel.hpp>

struct Config {};
struct Logger {
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
};
using Core = keel::bundle<Config, Logger>;

struct Server {
    using dependencies = keel::uses<Core>;
    using ordering = keel::after<Core>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Core, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
