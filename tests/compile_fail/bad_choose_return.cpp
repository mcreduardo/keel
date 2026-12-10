// Must not compile: Mode's choose() returns bool, not Pick.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static bool choose(const Config&) { return true; }
};

static_assert(!keel::isValid<keel::Boot<Config>, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Mode>();
}
