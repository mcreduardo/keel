// Must not compile: P, Q and R depend on each other in a cycle. The error names only them,
// not Outside, which merely depends on the cycle.
#include <keel.hpp>

struct P;
struct Q;
struct R;
struct P {
    using dependencies = keel::uses<R>;
    explicit P(dependencies) {}
};
struct Q {
    using dependencies = keel::uses<P>;
    explicit Q(dependencies) {}
};
struct R {
    using dependencies = keel::uses<Q>;
    explicit R(dependencies) {}
};
struct Outside {
    using dependencies = keel::uses<P>;
    explicit Outside(dependencies) {}
};

using Parts = keel::composition<Outside, P, Q, R>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
