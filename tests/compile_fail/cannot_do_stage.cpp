// Must not compile: Server takes part in keel::start_stop and has no start().
#include <keel.hpp>

struct Server {
    using lifecycle = keel::stages<keel::start_stop>;
    void stop() noexcept {}
};

using Parts = keel::composition<Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
