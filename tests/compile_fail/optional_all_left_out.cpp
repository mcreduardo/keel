// Must not compile: Spellcheck derives from Plugin without declaring it in
// keel::implements<...>, so keel::optional<keel::all<Plugin>> would silently be empty.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct Spellcheck : Plugin {};
struct PluginMenu {
    using dependencies = keel::uses<keel::optional<keel::all<Plugin>>>;
    explicit PluginMenu(dependencies) {}
};

using Parts = keel::composition<PluginMenu, Spellcheck>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
