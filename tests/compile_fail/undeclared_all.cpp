// Must not compile: all<HealthCheck>() without keel::all<HealthCheck> in keel::uses<...>.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct HealthEndpoint {
    using dependencies = keel::uses<>;
    explicit HealthEndpoint(dependencies d) { d.all<HealthCheck>(); }
};

int main() {}
