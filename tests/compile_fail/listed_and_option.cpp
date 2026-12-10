// Must not compile: Fast is an option of Mode and also in the main list, where it is always built.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static Pick choose(const Config&);
};

static_assert(!keel::isValid<keel::Boot<Config>, Mode, Fast>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Mode, Fast>();
}
