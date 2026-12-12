// Must not compile: HealthCheck is declared keel::all<HealthCheck>; use all().
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};
struct HealthEndpoint {
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies d) { d.get<HealthCheck>(); }
};

int main() {}
