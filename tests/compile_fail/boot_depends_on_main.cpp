// Must not compile: Settings is in keel::Boot<...>, which comes up first, and depends on
// Vault, which isn't.
#include <keel.hpp>

class Vault : public keel::Component<> {};
class Settings : public keel::Component<Vault> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static Pick choose(const Settings&) { return pick<Fast>(); }
};

static_assert(!keel::isValid<keel::Boot<Settings>, Vault, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Settings>, Vault, Mode>();
}
