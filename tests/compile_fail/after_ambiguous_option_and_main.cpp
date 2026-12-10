// Must not compile: Flusher comes after the one Cache, and when RedisCache is picked there
// are two.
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
class Flusher : public keel::Component<keel::After<Cache>> {};

static_assert(!keel::isValid<keel::Boot<Config>, Flusher, MemoryCache, Redis>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Flusher, MemoryCache, Redis>();
}
