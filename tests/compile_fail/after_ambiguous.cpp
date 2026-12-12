// Must not compile: keel::after<Storage> names one Storage, and two components provide it.
// keel::after<keel::all<Storage>> would come after both.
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
struct Backup {
    using ordering = keel::after<Storage>;
};

using Parts = keel::composition<Backup, DiskStorage, MemoryStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
