// Must not compile: keel::Boot<...> is listed twice; list every boot component in one.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Probe : public keel::Component<> {};
class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {
    static Pick choose(const Config&, const Probe&) { return pick<Fast>(); }
};

static_assert(!keel::isValid<keel::Boot<Config>, keel::Boot<Probe>, Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, keel::Boot<Probe>, Mode>();
}
