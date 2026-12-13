// Must not compile: the app lists a stage twice.
#include <keel.hpp>

struct Server {
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() noexcept {}
};

using Parts = keel::composition<Server>;
using Twice = keel::stages<keel::start_stop, keel::start_stop>;
static_assert(!keel::is_valid<Parts, Twice>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts, Twice> app;
}
