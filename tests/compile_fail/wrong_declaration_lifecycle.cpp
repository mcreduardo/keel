// Must not compile: `using lifecycle` takes keel::stages<keel::start_stop>, not the stage itself.
#include <keel.hpp>

struct Server {
    using lifecycle = keel::start_stop;
    void start() {}
    void stop() noexcept {}
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
