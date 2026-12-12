// Must not compile: keel destroys components during unwinding, so a destructor must not throw.
#include <keel.hpp>

struct Logger {
    ~Logger() noexcept(false) {}
};

using Parts = keel::composition<Logger>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
