// Must not compile: keel::all<keel::optional<Plugin>> is written keel::optional<keel::all<Plugin>>.
// The find() call adds no second error.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct PluginMenu {
    using dependencies = keel::uses<keel::all<keel::optional<Plugin>>>;
    explicit PluginMenu(dependencies d) { d.find<Plugin>(); }
};

using Parts = keel::composition<PluginMenu>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
