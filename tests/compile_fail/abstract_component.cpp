// Must not compile: Sink is abstract. Compose a concrete implementation instead.
#include <keel.hpp>

struct Sink {
    virtual ~Sink() = default;
    virtual void write() = 0;
};

using Parts = keel::composition<Sink>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
