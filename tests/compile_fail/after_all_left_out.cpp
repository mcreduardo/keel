// Must not compile: Spellcheck derives from Plugin without declaring it in
// keel::implements<...>, so keel::after<keel::all<Plugin>> would silently not wait for it.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct Spellcheck : Plugin {};
struct PluginMenu {
    using ordering = keel::after<keel::all<Plugin>>;
};

using Parts = keel::composition<PluginMenu, Spellcheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
