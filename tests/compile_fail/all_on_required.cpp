// Must not compile: Storage is a required dependency (one provider); use get().
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies d) { d.all<Storage>(); }
};

int main() {}
