// runtime_choices: decisions that depend on configuration, inside a composition that is
// checked at compile time.
//
//   a plain component that creates the configured implementation when constructed (Compression)
//   keel::boot<...>          what the choices read, constructed first           (Flags)
//   keel::choice<...>        options built only when selected                   (CacheChoice, TelemetryChoice)
//   keel::none               the empty option: a feature that is off            (TelemetryChoice)
//   keel::run<App>(&C::f)    construct, start, call a component's function, stop, destroy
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

// The command line, owned by main(): a keel::external.
struct CliArgs {
    int argc;
    char** argv;
};

// What the choices read: in keel::boot<...>, constructed before any choice is made.
class Flags {
public:
    using dependencies = keel::uses<CliArgs>;
    explicit Flags(dependencies d) {
        const CliArgs& args = d.get<CliArgs>();
        for (int i = 1; i < args.argc; ++i) {
            redis = redis || std::strcmp(args.argv[i], "--redis") == 0;
            memory = memory || std::strcmp(args.argv[i], "--memory") == 0;
            zip = zip || std::strcmp(args.argv[i], "--zip") == 0;
            telemetry = telemetry || std::strcmp(args.argv[i], "--telemetry") == 0;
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

class Compression : public Compressor {
public:
    using dependencies = keel::uses<Flags>;
    using provides = keel::implements<Compressor>;
    explicit Compression(dependencies d) {
        if (d.get<Flags>().zip) {
            impl_ = std::make_unique<ZipCompressor>();
        } else {
            impl_ = std::make_unique<NoCompressor>();
        }
    }
    const char* name() const override { return impl_->name(); }  // forwards to the chosen one

private:
    std::unique_ptr<Compressor> impl_;
};

// 2. Implementations that are components of their own (different dependencies, their own
// lifecycle): options of a keel::choice. Only the one selected is built; an option may bring
// its own dependencies (RedisConnection exists only with RedisCache).
struct Cache {
    virtual ~Cache() = default;
    virtual const char* kind() const = 0;
};

class RedisConnection {
public:
    using dependencies = keel::uses<Flags>;
    explicit RedisConnection(dependencies) {}
};

class RedisCache : public Cache {
public:
    using dependencies = keel::uses<RedisConnection>;
    using provides = keel::implements<Cache>;
    explicit RedisCache(dependencies) {}
    const char* kind() const override { return "redis"; }
};

class MemoryCache : public Cache {
public:
    using provides = keel::implements<Cache>;
    const char* kind() const override { return "memory"; }
};

using Redis = keel::bundle<RedisCache, RedisConnection>;

// Made once keel::boot<...> is constructed; reads only boot components (and externals).
struct CacheChoice : keel::choice<Redis, MemoryCache> {
    static selection choose(const Flags& flags) {
        if (flags.redis && flags.memory) throw std::runtime_error("choose one cache: --redis or --memory");
        return flags.redis ? select<Redis>() : select<MemoryCache>();
    }
};

// 3. A feature that may be off: keel::none is the empty option. Nothing outside the option
// may require Telemetry; keel::optional<Telemetry> does.
class Telemetry {
public:
    void count(const char* what) const { std::printf("  telemetry: %s\n", what); }
};

struct TelemetryChoice : keel::choice<Telemetry, keel::none> {
    static selection choose(const Flags& flags) { return flags.telemetry ? select<Telemetry>() : select<keel::none>(); }
};

// Uses the selected Cache, the Compressor, and Telemetry if it was selected.
class Service {
public:
    using dependencies = keel::uses<Cache, Compressor, keel::optional<Telemetry>>;
    explicit Service(dependencies d)
        : cache_(d.get<Cache>()), compressor_(d.get<Compressor>()), telemetry_(d.find<Telemetry>()) {}

    int serve() {
        std::printf("serving with the %s cache and %s compression\n", cache_.kind(), compressor_.name());
        if (telemetry_ != nullptr) telemetry_->count("request");
        return 0;
    }

private:
    const Cache& cache_;            // the option selected
    const Compressor& compressor_;  // always there
    const Telemetry* telemetry_;    // nullptr when not selected
};

using ServiceApp = keel::app<keel::composition<keel::external<CliArgs>, keel::boot<Flags>, Service, CacheChoice,
                                               TelemetryChoice, Compression>>;

int main(int argc, char** argv) try {
    CliArgs args{argc, argv};
    return keel::run<ServiceApp>(&Service::serve, args);
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());  // --redis --memory: thrown by CacheChoice::choose()
    return 1;
}
