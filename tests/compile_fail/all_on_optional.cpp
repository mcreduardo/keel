// Must not compile: Storage is declared keel::optional<Storage>; use find().
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct Service {
    using dependencies = keel::uses<keel::optional<Storage>>;
    explicit Service(dependencies d) { d.all<Storage>(); }
};

int main() {}
