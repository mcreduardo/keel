// Must not compile: Logger is in keel::Boot<...>, but no choose() reads it, directly or
// through its dependencies.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Logger : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static Pick choose(const Config&) { return pick<Fast>(); }
};

static_assert(!keel::isValid<keel::Boot<Config, Logger>, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config, Logger>, Mode>();
}
