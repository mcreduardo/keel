// Must not compile: Plugin is declared keel::optional<keel::all<Plugin>>; use all().
#include <keel.hpp>

struct Plugin {
    virtual ~Plugin() = default;
};
struct PluginMenu {
    using dependencies = keel::uses<keel::optional<keel::all<Plugin>>>;
    explicit PluginMenu(dependencies d) { d.find<Plugin>(); }
};

int main() {}
