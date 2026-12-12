// Must not compile: A and B form a cycle, and so do C and D. Middle sits between the two
// cycles without being on one, so the error must not name it.
#include <keel.hpp>

struct A;
struct B;
struct C;
struct D;
struct Middle;
struct A {
    using dependencies = keel::uses<B>;
    explicit A(dependencies) {}
};
struct B {
    using dependencies = keel::uses<A>;
    explicit B(dependencies) {}
};
struct Middle {
    using dependencies = keel::uses<A>;
    explicit Middle(dependencies) {}
};
struct C {
    using dependencies = keel::uses<Middle, D>;
    explicit C(dependencies) {}
};
struct D {
    using dependencies = keel::uses<C>;
    explicit D(dependencies) {}
};

using Parts = keel::composition<A, B, Middle, C, D>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
