// Must not compile: run(&Shell::serve) calls serve() on the one provider of Shell, which
// is in an option that may not be picked.
#include <keel.hpp>

struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};

class Config : public keel::Component<> {};
class Terminal : public keel::Component<>, public keel::Provides<Shell>, public Shell {
public:
    int serve() override { return 0; }
};
struct Shells : keel::Choice<Terminal, keel::None> {
    static Pick choose(const Config&) { return pick<Terminal>(); }
};

static_assert(keel::isValid<keel::Boot<Config>, Shells>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Shells>();
    return app.run(&Shell::serve);
}
