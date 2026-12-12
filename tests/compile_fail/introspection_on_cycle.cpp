// Must not compile: P and Q depend on each other. init_order(), to_dot() and timings() on the
// app add no error of their own (the init order is incomplete).
#include <keel.hpp>

#include <string>

struct P;
struct Q;
struct P {
    using dependencies = keel::uses<Q>;
    explicit P(dependencies) {}
};
struct Q {
    using dependencies = keel::uses<P>;
    explicit Q(dependencies) {}
};
struct Logger {};

using Parts = keel::composition<P, Q, Logger>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    constexpr auto order = keel::app<Parts>::init_order();
    const std::string dot = app.to_dot();
    return static_cast<int>(order.size() + dot.size() + app.timings().size());
}
