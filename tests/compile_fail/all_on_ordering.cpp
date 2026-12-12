// Must not compile: keel::after<keel::all<Plugin>> is ordering only, so PluginMenu can't use
// the plugins.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct Spellcheck : Plugin {
    using provides = keel::implements<Plugin>;
};
struct PluginMenu {
    using dependencies = keel::uses<>;
    using ordering = keel::after<keel::all<Plugin>>;
    explicit PluginMenu(dependencies d) { d.all<Plugin>(); }
};

using Parts = keel::composition<PluginMenu, Spellcheck>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
