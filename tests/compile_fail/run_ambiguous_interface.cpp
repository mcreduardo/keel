// Must not compile: run(&Shell::serve) needs one Shell, and two components provide it.
#include <keel.hpp>

struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};
struct Terminal : Shell {
    using provides = keel::implements<Shell>;
    int serve() override { return 0; }
};
struct Console : Shell {
    using provides = keel::implements<Shell>;
    int serve() override { return 0; }
};

using Parts = keel::composition<Terminal, Console>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Shell::serve);
}
