// Must not compile: A needs one Storage, and B and C provide it. C depends on A, which would
// also make a cycle through C if A were ordered after both; the ambiguity is the one error.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct A;
struct B : Storage {
    using provides = keel::implements<Storage>;
};
struct C : Storage {
    using dependencies = keel::uses<A>;
    using provides = keel::implements<Storage>;
    explicit C(dependencies) {}
};
struct A {
    using dependencies = keel::uses<Storage>;
    explicit A(dependencies) {}
};

using Parts = keel::composition<A, B, C>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
