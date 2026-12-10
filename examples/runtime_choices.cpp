// runtime_choices: decisions that depend on configuration, inside a composition that is
// checked at compile time.
//
//   a plain component that creates the configured implementation in init()   (Compression)
//   keel::Boot<...>          what the choices read, built and initialized first (Flags)
//   keel::Choice<...>        options built only when picked                     (CacheChoice, TelemetryChoice)
//   keel::None               the empty option: a feature that is off            (TelemetryChoice)
//   keel::run<App>(&C::f)    init, start, call a component's function, stop, deinit
//
// Build: c++ -std=c++20 -I.. runtime_choices.cpp -o runtime_choices     (Linux: add -pthread)
// Run:   ./runtime_choices                       memory cache, no compression, no telemetry
//        ./runtime_choices --redis --zip --telemetry
//        ./runtime_choices --redis --memory      choose() throws: exit code 1

#include "keel.hpp"

#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>

class Flags : public keel::Component<> {
public:
    Flags(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) {
            redis = redis || std::strcmp(argv[i], "--redis") == 0;
            memory = memory || std::strcmp(argv[i], "--memory") == 0;
            zip = zip || std::strcmp(argv[i], "--zip") == 0;
            telemetry = telemetry || std::strcmp(argv[i], "--telemetry") == 0;
        }
    }
    bool redis = false;
    bool memory = false;
    bool zip = false;
    bool telemetry = false;
};

// 1. The first choice: implementations that need the same dependencies (here none) are
// plain classes, and one component creates the configured one.
struct Compressor {
    virtual ~Compressor() = default;
    virtual const char* name() const = 0;
};
class ZipCompressor : public Compressor {
public:
    const char* name() const override { return "zip"; }
};
class NoCompressor : public Compressor {
public:
    const char* name() const override { return "no"; }
};

class Compression : public keel::Component<Flags>, public keel::Provides<Compressor>, public Compressor {
public:
    const char* name() const override { return impl_->name(); }  // forwards to the chosen one

private:
    void init() override {
        if (getComponent<Flags>().zip) {
            impl_ = std::make_unique<ZipCompressor>();
        } else {
            impl_ = std::make_unique<NoCompressor>();
        }
    }
    std::unique_ptr<Compressor> impl_;
};

// 2. Implementations that are components of their own (different dependencies, their own
// lifecycle): options of a keel::Choice. Only the one picked is built; an option may bring
// its own dependencies (RedisConnection exists only with RedisCache).
struct Cache {
    virtual ~Cache() = default;
    virtual const char* kind() const = 0;
};

class RedisConnection : public keel::Component<Flags> {};

class RedisCache : public keel::Component<RedisConnection>, public keel::Provides<Cache>, public Cache {
public:
    const char* kind() const override { return "redis"; }
};

class MemoryCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {
public:
    const char* kind() const override { return "memory"; }
};

using Redis = keel::Bundle<RedisCache, RedisConnection>;

// Made once keel::Boot<...> is initialized; reads only boot components.
struct CacheChoice : keel::Choice<Redis, MemoryCache> {
    static Pick choose(const Flags& flags) {
        if (flags.redis && flags.memory) throw std::runtime_error("choose one cache: --redis or --memory");
        return flags.redis ? pick<Redis>() : pick<MemoryCache>();
    }
};

// 3. A feature that may be off: keel::None is the empty option. Nothing outside the option
// may require Telemetry; keel::Optional<Telemetry> does.
class Telemetry : public keel::Component<> {
public:
    void count(const char* what) const { std::printf("  telemetry: %s\n", what); }
};

struct TelemetryChoice : keel::Choice<Telemetry, keel::None> {
    static Pick choose(const Flags& flags) { return flags.telemetry ? pick<Telemetry>() : pick<keel::None>(); }
};

// Uses the picked Cache, the Compressor, and Telemetry if it was picked.
class Service : public keel::Component<Cache, Compressor, keel::Optional<Telemetry>> {
public:
    int serve() {
        std::printf("serving with the %s cache and %s compression\n", cache_->kind(), compressor_->name());
        if (telemetry_ != nullptr) telemetry_->count("request");
        return 0;
    }

private:
    void init() override {
        cache_ = &getComponent<Cache>();            // the option picked
        compressor_ = &getComponent<Compressor>();  // always there
        telemetry_ = findComponent<Telemetry>();    // nullptr when not picked
    }

    const Cache* cache_ = nullptr;
    const Compressor* compressor_ = nullptr;
    const Telemetry* telemetry_ = nullptr;
};

using ServiceApp = keel::App<keel::Boot<Flags>, Service, CacheChoice, TelemetryChoice, Compression>;

int main(int argc, char** argv) try {
    return keel::run<ServiceApp>(&Service::serve, argc, argv);
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());  // --redis --memory: thrown by CacheChoice::choose()
    return 1;
}
