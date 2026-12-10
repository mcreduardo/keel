// Must not compile: Fast is an option of Mode twice.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Fast : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Fast> {
    static Pick choose(const Config&);
};

static_assert(!keel::isValid<keel::Boot<Config>, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Mode>();
}
