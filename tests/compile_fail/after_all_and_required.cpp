// Must not compile: Plugin and keel::after<keel::all<Plugin>> name the same dependency.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct Spellcheck : Plugin {
    using provides = keel::implements<Plugin>;
};
struct PluginMenu {
    using dependencies = keel::uses<Plugin>;
    using ordering = keel::after<keel::all<Plugin>>;
    explicit PluginMenu(dependencies) {}
};

using Parts = keel::composition<PluginMenu, Spellcheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
