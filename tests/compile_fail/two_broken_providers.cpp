// Must not compile, with two errors, one per mistaken provider of Storage: DiskStorage
// derives from Storage privately, and MemoryStorage doesn't derive from it. Service, which
// needs one Storage, isn't reported too.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
class DiskStorage : Storage {
public:
    using provides = keel::implements<Storage>;
};
struct MemoryStorage {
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
