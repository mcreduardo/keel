// Must not compile: HealthCheck and keel::All<HealthCheck> name the same dependency. The
// getAll call adds no second error.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};

class Database : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};

class HealthEndpoint : public keel::Component<HealthCheck, keel::All<HealthCheck>> {
public:
    HealthEndpoint() { getAll<HealthCheck>(); }
};

static_assert(!keel::isValid<HealthEndpoint, Database>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<HealthEndpoint, Database>();
}
