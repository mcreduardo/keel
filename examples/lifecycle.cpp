// lifecycle: constructor, start/stop, destructor, ordering-only dependencies, the ways to
// drive an app, and what happens when startup fails.
//
//   construct (dependency order) -> start() -> ... -> stop() -> destroy;
//   stop() and destruction in reverse order.
//
// start() and stop() are a stage, keel::start_stop: a component takes part if it says so,
// `using lifecycle = keel::stages<keel::start_stop>;`. run(fn) brings the stages up, calls
// fn, and brings them down.
//
// Build: c++ -std=c++20 -I.. lifecycle.cpp -o lifecycle     (Linux: add -pthread)
// Run:   ./lifecycle            the ways to drive an app
//        ./lifecycle --fail     the HttpServer's start() throws: watch the rollback

#include "keel.hpp"

#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string_view>

// Prints "<what> <component>", e.g. "init   Logger".
void say(std::string_view what, std::string_view component) {
    std::printf("  %-6.*s %.*s\n", static_cast<int>(what.size()), what.data(), static_cast<int>(component.size()),
                component.data());
}

// Parsed by main(), passed to the app: a keel::external.
struct Options {
    Options(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) failStart = failStart || std::strcmp(argv[i], "--fail") == 0;
    }
    bool failStart = false;
};

class Logger {
public:
    Logger() { say("init", "Logger"); }
    ~Logger() { say("deinit", "Logger"); }
};

class Database {
public:
    using dependencies = keel::uses<Logger>;
    using lifecycle = keel::stages<keel::start_stop>;

    explicit Database(dependencies) { say("init", "Database"); }  // connect
    ~Database() { say("deinit", "Database"); }                     // disconnect

    void start() { say("start", "Database"); }  // accept queries
    void stop() noexcept { say("stop", "Database"); }
};

// Runs the schema migrations in its constructor. Nobody calls it, but the server must not
// start serving before it has run.
class Migrations {
public:
    using dependencies = keel::uses<Database>;
    explicit Migrations(dependencies) { say("init", "Migrations"); }
};

class HttpServer {
public:
    using dependencies = keel::uses<Options, Database, Logger>;
    using ordering = keel::after<Migrations>;  // ordering only: no access to Migrations
    using lifecycle = keel::stages<keel::start_stop>;

    explicit HttpServer(dependencies d) : options_(d.get<Options>()) { say("init", "HttpServer"); }  // bind
    ~HttpServer() { say("deinit", "HttpServer"); }

    void start() {
        if (options_.failStart) throw std::runtime_error("cannot listen on port 8080");
        say("start", "HttpServer");  // accept connections once everything else is up
    }
    void stop() noexcept { say("stop", "HttpServer"); }  // stop accepting, before the Database stops
    int requests() const { return 3; }

private:
    const Options& options_;
};

using Server = keel::app<keel::composition<keel::external<Options>, HttpServer, Migrations, Database, Logger>>;

int main(int argc, char** argv) try {
    Options options(argc, argv);

    std::printf("== run(fn): start, fn, stop; the destructor deinitializes\n");
    {
        Server app(options);  // constructs every component
        const int served = app.run([](Server& running) {
            std::printf("  ... running\n");
            return running.get<HttpServer>().requests();
        });
        std::printf("  run returned %d\n", served);
    }  // destroyed here, in reverse order

    std::printf("== keel::run with a member function\n");
    const int served = keel::run<Server>(&HttpServer::requests, options);
    std::printf("  run returned %d\n", served);

    std::printf("== step by step, as a test would (keel::testing)\n");
    {
        Server app(options);
        keel::testing::up<keel::start_stop>(app);
        std::printf("  ... running\n");
        keel::testing::down<keel::start_stop>(app);  // the destructor would do it too
    }
} catch (const std::exception& e) {
    // A failed start(): the components already started are stopped, then every component is
    // destroyed, both in reverse order, and the exception arrives here unchanged.
    std::printf("startup failed: %s\n", e.what());
    return 1;
}
