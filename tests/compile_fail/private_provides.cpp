// Must not compile: DiskStorage declares what it provides in the private part of the class,
// where keel can't read it.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
class DiskStorage : public Storage {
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
