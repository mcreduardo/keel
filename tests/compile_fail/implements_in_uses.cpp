// Must not compile: keel::implements<Storage> is listed in keel::uses<...>; it is a declaration
// of its own. Service, which depends on Storage, isn't reported too.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using dependencies = keel::uses<keel::implements<Storage>>;
    explicit DiskStorage(dependencies) {}
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<Service, DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
