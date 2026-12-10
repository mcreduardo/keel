// Must not compile: Mode has no `static Pick choose(...)`.
#include <keel.hpp>

class Fast : public keel::Component<> {};
class Small : public keel::Component<> {};
struct Mode : keel::Choice<Fast, Small> {};

static_assert(!keel::isValid<Mode>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<Mode>();
}
