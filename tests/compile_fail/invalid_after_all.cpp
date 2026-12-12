// Must not compile: keel::after<keel::all<const Plugin>> could never match.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct PluginMenu {
    using ordering = keel::after<keel::all<const Plugin>>;
};

using Parts = keel::composition<PluginMenu>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
