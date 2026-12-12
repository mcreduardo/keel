// Must not compile: DiskStorage lists Storage in keel::implements<...> but doesn't derive
// from it. The root's get<Storage>() adds no second error.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage {
    using provides = keel::implements<Storage>;
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<Service, DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.get<Storage>();
}
