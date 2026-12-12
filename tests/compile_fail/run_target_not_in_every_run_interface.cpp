// Must not compile: run(&Shell::serve) calls serve() on the one provider of Shell, which is
// in an option that may not be picked.
#include <keel.hpp>

struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};
struct Config {};
struct Terminal : Shell {
    using provides = keel::implements<Shell>;
    int serve() override { return 0; }
};
struct Shells : keel::choice<Terminal, keel::none> {
    static selection choose(const Config&) { return select<Terminal>(); }
};

using Parts = keel::composition<keel::boot<Config>, Shells>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Shell::serve);
}
