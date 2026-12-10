// Must not compile: pick<Logger>() names a type that isn't one of Mode's options.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Logger : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static Pick choose(const Config&) { return pick<Logger>(); }
};

static_assert(keel::isValid<keel::Boot<Config>, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Mode>();
}
