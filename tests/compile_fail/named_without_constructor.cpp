// Must not compile: keel::named<T, "..."> needs T(dependencies, std::string_view).
#include <keel.hpp>

struct Config {};
struct Uart {
    using dependencies = keel::uses<Config>;
    explicit Uart(dependencies) {}
};

using Parts = keel::composition<Config, keel::named<Uart, "gps">>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
