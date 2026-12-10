// Must not compile: Repository needs one Cache, and when RedisCache is picked there are two:
// MemoryCache is always there.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
};

class Config : public keel::Component<> {};
class RedisCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
class MemoryCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
struct Redis : keel::Choice<RedisCache, keel::None> {
    static Pick choose(const Config&) { return pick<RedisCache>(); }
};
class Repository : public keel::Component<Cache> {};

static_assert(!keel::isValid<keel::Boot<Config>, Repository, MemoryCache, Redis>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Repository, MemoryCache, Redis>();
}
