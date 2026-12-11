// lifecycle: constructor (init), start/stop, destructor (deinit), ordering-only
// dependencies, the ways to drive an App, and what happens when startup fails.
//
//   construct (dependency order) -> start() -> ... -> stop() -> destroy;
//   stop() and destruction in reverse order.
//
// Build: c++ -std=c++20 -I.. lifecycle.cpp -o lifecycle     (Linux: add -pthread)
// Run:   ./lifecycle            the three ways to drive an App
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

class Options : public keel::Component<> {
public:
    Options(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) failStart = failStart || std::strcmp(argv[i], "--fail") == 0;
    }
    bool failStart = false;
};

class Logger : public keel::Component<> {
public:
    Logger() { say("init", componentName()); }
    ~Logger() override { say("deinit", componentName()); }
};

class Database : public keel::Component<Logger> {
public:
    Database() { say("init", componentName()); }              // connect
    ~Database() override { say("deinit", componentName()); }  // disconnect

private:
    void start() override { say("start", componentName()); }  // accept queries
    void stop() noexcept override { say("stop", componentName()); }
};

// Runs the schema migrations in its constructor. Nobody calls it, but the server must not
// start serving before it has run.
class Migrations : public keel::Component<Database> {
public:
    Migrations() { say("init", componentName()); }
};

// keel::After<Migrations>: ordering only (no access to Migrations).
class HttpServer : public keel::Component<Options, Database, Logger, keel::After<Migrations>> {
public:
    HttpServer() { say("init", componentName()); }  // bind the socket
    ~HttpServer() override { say("deinit", componentName()); }
    int requests() const { return 3; }

private:
    void start() override {
        if (getComponent<Options>().failStart) throw std::runtime_error("cannot listen on port 8080");
        say("start", componentName());  // accept connections once everything else is up
    }
    void stop() noexcept override { say("stop", componentName()); }  // stop accepting, before the Database stops
};

using Server = keel::App<HttpServer, Migrations, Database, Logger, Options>;

int main(int argc, char** argv) try {
    std::printf("== run(fn): start, fn, stop; the destructor deinitializes\n");
    {
        Server app(argc, argv);
        const int served = app.run([](Server& running) {
            std::printf("  ... running\n");
            return running.getComponent<HttpServer>().requests();
        });
        std::printf("  run returned %d\n", served);
    }  // destroyed here, in reverse order

    std::printf("== keel::run with a member function\n");
    const int served = keel::run<Server>(&HttpServer::requests, argc, argv);
    std::printf("  run returned %d\n", served);

    std::printf("== step by step\n");
    {
        Server app(argc, argv);  // constructs every component
        app.start();
        std::printf("  ... running\n");
        app.stop();  // the destructor would do it too
    }
} catch (const std::exception& e) {
    // A failed start(): the components already started are stopped, then every component is
    // destroyed, both in reverse order, and the exception arrives here unchanged.
    std::printf("startup failed: %s\n", e.what());
    return 1;
}
