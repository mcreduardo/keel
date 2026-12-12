# A whole application

[keel](../README.md) › docs › A whole application

One small service that uses the main features together: the command line as an external,
configuration, an optional component, an ordering-only dependency, an implementation
chosen at runtime (`keel::boot` and `keel::choice`), a stage, a composition guard, and the
construction order and timings. The code blocks on this page, in order, are one program.

```sh
./service                 # in-memory storage, metrics on
./service db --no-metrics # storage in the database, no metrics
```

## Configuration

The command line belongs to `main()`, which passes it to the app as an external. A
settings struct is filled from it. `Config` is the only component that reads the command
line; the others ask `Config`.

```cpp
#include "keel.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

struct CliArgs {
    int argc;
    char** argv;
};

struct Settings {
    std::string storage = "memory";  // or "db"
    bool metrics = true;
    int port = 8080;
};

class Config {
public:
    using dependencies = keel::uses<CliArgs>;

    explicit Config(dependencies d) {
        const CliArgs& args = d.get<CliArgs>();
        for (int i = 1; i < args.argc; ++i) {
            const std::string_view arg = args.argv[i];
            if (arg == "--no-metrics") settings_.metrics = false;
            else settings_.storage = arg;
        }
    }
    const Settings& settings() const { return settings_; }

private:
    Settings settings_;
};

class Logger {
public:
    using dependencies = keel::uses<Config>;

    explicit Logger(dependencies) { info("logger up"); }
    ~Logger() { info("logger down"); }  // the last to go
    void info(const std::string& message) const { std::printf("[info] %s\n", message.c_str()); }
};
```

## An optional component

Configuration decides whether `Metrics` exists: it is an option of a `keel::choice`, picked
once `Config` is constructed, and `keel::none` is the other option. `Database` works
without it (`keel::optional`; a plain `Metrics` in its `keel::uses` wouldn't compile). See
[Decisions at runtime](runtime-decisions.md) and
[Dependencies](dependencies.md#optional-keeloptionalt).

```cpp
class Metrics {
public:
    void count() { ++count_; }
    int total() const { return count_; }

private:
    int count_ = 0;
};

struct MetricsChoice : keel::choice<Metrics, keel::none> {
    static selection choose(const Config& config) {
        return config.settings().metrics ? select<Metrics>() : select<keel::none>();
    }
};

class Database {
public:
    using dependencies = keel::uses<Logger, keel::optional<Metrics>>;

    explicit Database(dependencies d) : logger_(d.get<Logger>()), metrics_(d.find<Metrics>()) {
        logger_.info(metrics_ != nullptr ? "db connected (with metrics)" : "db connected");
    }
    ~Database() { logger_.info("db disconnected"); }

    void query(const std::string& sql) {
        if (metrics_ != nullptr) metrics_->count();
        logger_.info("db: " + sql);
    }

private:
    const Logger& logger_;
    Metrics* metrics_;  // nullptr: not picked
};

// Nobody calls it; the server must only start after it ran (keel::after below).
class Migrations {
public:
    using dependencies = keel::uses<Database>;
    explicit Migrations(dependencies d) { d.get<Database>().query("migrate schema"); }
};
```

## An implementation chosen at runtime

Two implementations of `Storage`, options of one `keel::choice`; only the one picked is
built. They are components of their own because they need different dependencies: only
`DatabaseStorage` uses the `Database`. (When the implementations need the same ones, one
component that creates the configured implementation is simpler: see
[Decisions at runtime](runtime-decisions.md).) Dependents just use `Storage`.

```cpp
struct Storage {
    virtual ~Storage() = default;
    virtual void put(const std::string& key, const std::string& value) = 0;
};

class MemoryStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
    void put(const std::string& key, const std::string& value) override { data_[key] = value; }

private:
    std::map<std::string, std::string> data_;
};

class DatabaseStorage : public Storage {
public:
    using dependencies = keel::uses<Database>;
    using provides = keel::implements<Storage>;

    explicit DatabaseStorage(dependencies d) : database_(d.get<Database>()) {}
    void put(const std::string& key, const std::string& value) override { database_.query("put " + key + "=" + value); }

private:
    Database& database_;
};

// Reads only Config, which keel::boot<Config> constructs first (below).
struct StorageChoice : keel::choice<MemoryStorage, DatabaseStorage> {
    static selection choose(const Config& config) {
        const std::string& storage = config.settings().storage;
        if (storage == "memory") return select<MemoryStorage>();
        if (storage == "db") return select<DatabaseStorage>();
        throw std::runtime_error("unknown storage '" + storage + "'");
    }
};
```

## The top of the graph

`HttpServer` uses the chosen `Storage`, and comes after `Migrations` without using it
(`keel::after`). It takes part in `keel::start_stop`: `start()` runs once every component
is constructed, `stop()` after `main()`'s code returns. Its `serve()` is what `main()`
runs.

```cpp
class HttpServer {
public:
    using dependencies = keel::uses<Config, Logger, Storage>;
    using ordering = keel::after<Migrations>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit HttpServer(dependencies d)
        : logger_(d.get<Logger>()), storage_(d.get<Storage>()), port_(d.get<Config>().settings().port) {}

    void start() { logger_.info("listening on port " + std::to_string(port_)); }
    void stop() noexcept { logger_.info("stopped accepting"); }

    int serve() {
        for (int i = 0; i < 3; ++i) storage_.put("request" + std::to_string(i), "ok");
        logger_.info("served 3 requests");
        return 0;
    }

private:
    const Logger& logger_;
    Storage& storage_;  // the one picked
    int port_;
};
```

## The composition root

The components in any order, grouped with a bundle; the command line as an external; and
`keel::boot<Config>`: what the choices read, constructed first. The guard checks a variant
this program doesn't run (one without metrics at all), so it can't rot. The construction
order is known at compile time: the external comes first, then `Config`. See
[Composing an application](composition.md).

```cpp
using Core = keel::bundle<Logger, Database, Migrations>;
using Parts = keel::composition<keel::external<CliArgs>, keel::boot<Config>, HttpServer, Core, MetricsChoice, StorageChoice>;
using Service = keel::app<Parts>;

static_assert(keel::require_valid<keel::composition<keel::external<CliArgs>, keel::boot<Config>, HttpServer, Core, StorageChoice>>);
static_assert(Service::init_order()[1] == "Config");

int main(int argc, char** argv) try {
    CliArgs args{argc, argv};
    Service app(args);  // constructs every component
    return app.run([](Service& running) {
        const int code = running.get<HttpServer>().serve();
        for (const keel::timing& t : running.timings()) {
            std::printf("  %-9s %-16.*s %8.3f ms\n", keel::to_string(t.step).data(),
                        static_cast<int>(t.component.size()), t.component.data(),
                        std::chrono::duration<double, std::milli>(t.duration).count());
        }
        return code;
    });
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
```

Things to try:

- Run it with `db` and with `--no-metrics`, and compare the output and the timings.
- Run it with `cloud`: `StorageChoice::choose()` throws `unknown storage 'cloud'` once
  `Config` is constructed, and nothing else is built.
- Make `HttpServer` use `Metrics`: the app fails with
  `NotInEveryRun<HttpServer, Metrics, MetricsChoice>`, and the guard, which has no metrics
  at all, with `MissingDependency<HttpServer, Metrics>`. `keel::optional<Metrics>` compiles.
- Make `Database` use `HttpServer`: the build fails with a `DependencyCycle` naming the
  components on the cycle.
- Remove `using lifecycle = ...` from `HttpServer`: the build fails with
  `UndeclaredLifecycle<HttpServer, keel::start_stop>`, since keel would never call its
  `start()`.
- Print `app.to_dot()` and render it with Graphviz
  ([Inspecting and testing](inspection-and-testing.md#the-dependency-graph)).
