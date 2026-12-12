// Must not compile: DiskStorage implements Storage, but derives from it privately, so it
// can't be used as one.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
class DiskStorage : Storage {
public:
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
}
