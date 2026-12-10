// Must not compile: keel::All<HealthCheck> is never empty, and every provider of
// HealthCheck is in an option that may not be picked. Depend on keel::Optional<keel::All<HealthCheck>>.
#include <keel.hpp>

struct HealthCheck {
    virtual ~HealthCheck() = default;
};

class Config : public keel::Component<> {};
class DiskCheck : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};
class NetCheck : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};
struct Checks : keel::Choice<DiskCheck, NetCheck, keel::None> {
    static Pick choose(const Config&) { return pick<DiskCheck>(); }
};
class HealthEndpoint : public keel::Component<keel::All<HealthCheck>> {};

static_assert(!keel::isValid<keel::Boot<Config>, HealthEndpoint, Checks>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, HealthEndpoint, Checks>();
}
