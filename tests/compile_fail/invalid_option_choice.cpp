// Must not compile: a choice can't be an option of another.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Inner : keel::Choice<Fast, Small> {
    static Pick choose(const Config&);
};
struct Outer : keel::Choice<Inner, keel::None> {
    static Pick choose(const Config&);
};

static_assert(!keel::isValid<keel::Boot<Config>, Outer>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Outer>();
}
