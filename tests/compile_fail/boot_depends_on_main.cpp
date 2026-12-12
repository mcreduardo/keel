// Must not compile: Settings is in keel::boot<...>, which comes up first, and depends on
// Vault, which isn't.
#include <keel.hpp>

struct Vault {};
struct Settings {
    using dependencies = keel::uses<Vault>;
    explicit Settings(dependencies) {}
};
struct Fast {};
struct Small {};
struct Mode : keel::choice<Fast, Small> {
    static selection choose(const Settings&) { return select<Fast>(); }
};

using Parts = keel::composition<keel::boot<Settings>, Vault, Mode>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
