// async: slow constructors and start() off the main thread. Where steps run is the app's
// policy, its third template argument; the components don't change.
//
//   keel::sequential (default)   everything on the calling thread, in order
//   keel::own_thread<Cs...>      each listed component's constructor, stages and destructor on
//                                a thread of its own; the others on the calling thread
//   keel::parallel               constructors and up stages of independent components at the
//                                same time, on a pool; down stages and destructors in reverse
//                                order on the calling thread
//
// Database and Cache take ~100 ms to connect and don't depend on each other, so they connect
// at the same time. Meanwhile the main thread constructs what doesn't wait for them
// (AuditLog). Feed's start() (subscribing) is slow too. Components with no dependency path
// between them may run at the same time: the Logger they all share is thread-safe.
//
// Build: c++ -std=c++20 -I.. async.cpp -o async     (Linux: add -pthread)
// Run:   ./async              keel::own_thread<Database, Cache, Feed>
//        ./async --parallel   keel::parallel
//        ./async --sync       the own_thread app, everything on the main thread (to debug)

#include "keel.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>

static const std::thread::id mainThread = std::this_thread::get_id();

// Shared by every component, so it must be thread-safe.
class Logger {
public:
    // Simulates `ms` of work, then prints which thread did it.
    void step(std::string_view component, std::string_view what, int ms = 0) const {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        const std::lock_guard lock(mutex_);
        const char* thread = std::this_thread::get_id() == mainThread ? "main" : "other";
        std::printf("  %-6.*s %-10.*s (%s thread)\n", static_cast<int>(what.size()), what.data(),
                    static_cast<int>(component.size()), component.data(), thread);
    }

private:
    mutable std::mutex mutex_;
};

class Config {
public:
    using dependencies = keel::uses<Logger>;
    explicit Config(dependencies d) { d.get<Logger>().step("Config", "init", 20); }
};

// Slow to connect. They don't depend on each other.
class Database {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit Database(dependencies d) { d.get<Logger>().step("Database", "init", 100); }
};

class Cache {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit Cache(dependencies d) { d.get<Logger>().step("Cache", "init", 100); }
};

// Doesn't wait for the slow ones: the main thread constructs it while they connect.
class AuditLog {
public:
    using dependencies = keel::uses<Logger>;
    explicit AuditLog(dependencies d) { d.get<Logger>().step("AuditLog", "init", 20); }
};

// Reports the Database's pool size, so it comes after it (ordering only).
class Metrics {
public:
    using dependencies = keel::uses<Logger>;
    using ordering = keel::after<Database>;
    explicit Metrics(dependencies d) { d.get<Logger>().step("Metrics", "init", 20); }
};

// Subscribing takes a while. start() must return; work that runs until stop() belongs on a
// thread the component starts here and joins in stop().
class Feed {
public:
    using dependencies = keel::uses<Logger>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit Feed(dependencies d) : logger_(d.get<Logger>()) {}
    void start() { logger_.step("Feed", "start", 50); }
    void stop() noexcept { logger_.step("Feed", "stop"); }

private:
    const Logger& logger_;
};

class HttpServer {
public:
    using dependencies = keel::uses<Database, Cache, Logger, keel::optional<Metrics>>;
    using lifecycle = keel::stages<keel::start_stop>;
    explicit HttpServer(dependencies d) : logger_(d.get<Logger>()) { logger_.step("HttpServer", "init", 20); }
    void start() { logger_.step("HttpServer", "start"); }
    void stop() noexcept { logger_.step("HttpServer", "stop"); }

private:
    const Logger& logger_;
};

using Parts = keel::composition<HttpServer, Metrics, Database, Cache, Config, AuditLog, Feed, Logger>;
using Lifecycle = keel::stages<keel::start_stop>;
using OwnThreads = keel::app<Parts, Lifecycle, keel::own_thread<Database, Cache, Feed>>;
using Parallel = keel::app<Parts, Lifecycle, keel::parallel>;

template <class App>
void serve(bool sync) {
    const auto begin = std::chrono::steady_clock::now();
    std::printf("init:\n");
    // Constructing returns when every constructor has finished, on whichever thread.
    std::optional<App> app;
    if (sync) {
        app.emplace(keel::disable_async_for_debugging);
    } else {
        app.emplace();
    }
    const auto initDone = std::chrono::steady_clock::now();

    std::printf("start:\n");
    app->run([] { std::printf("stop:\n"); });  // stop() in reverse order
    app.reset();                               // destroys the components, in reverse order

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(initDone - begin);
    std::printf("init took %lld ms\n", static_cast<long long>(ms.count()));
}

int main(int argc, char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "--parallel") {
        serve<Parallel>(false);
    } else {
        serve<OwnThreads>(mode == "--sync");
    }
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
