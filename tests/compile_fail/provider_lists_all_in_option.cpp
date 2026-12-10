// Must not compile: AllChecks provides HealthCheck and lists keel::All<HealthCheck>. It is
// an option of a choice, but the cycle is the one error.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};

class DiskCheck : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};
class AllChecks : public keel::Component<keel::All<HealthCheck>>, public keel::Provides<HealthCheck>,
                  public HealthCheck {};
struct Checks : keel::Choice<AllChecks, keel::None> {
    static Pick choose() { return pick<AllChecks>(); }
};

static_assert(!keel::isValid<Checks, DiskCheck>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<Checks, DiskCheck>();
}
