// Must not compile: keel::start_stop needs stop() to be noexcept.
#include <keel.hpp>

struct Server {
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() {}
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
