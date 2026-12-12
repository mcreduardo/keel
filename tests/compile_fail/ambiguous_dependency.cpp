// Must not compile: Service needs one Storage, and two components provide it.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct MemoryStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct Service {
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<Service, DiskStorage, MemoryStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
