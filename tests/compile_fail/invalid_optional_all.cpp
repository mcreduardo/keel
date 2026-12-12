// Must not compile: keel::optional<keel::all<keel::optional<Plugin>>> could never match.
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct PluginMenu {
    using dependencies = keel::uses<keel::optional<keel::all<keel::optional<Plugin>>>>;
    explicit PluginMenu(dependencies) {}
};

using Parts = keel::composition<PluginMenu>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
