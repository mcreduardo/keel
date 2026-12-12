// telemetryd: a small telemetry agent. It reads samples from a few (fake) devices,
// aggregates them on a worker pool, and exports a summary. Six components and the command
// line, each declaring what it uses; main() only lists them.
//
// Build: c++ -std=c++20 -I.. telemetryd.cpp -o telemetryd     (Linux: add -pthread)
// Run:   ./telemetryd --rounds 3
//
// On Compiler Explorer (godbolt.org), include the header by URL instead:
//   #include <https://raw.githubusercontent.com/mcreduardo/keel/main/keel.hpp>
// and add "--rounds 3" as execution arguments.
//
// Try it:
//   - remove WorkerPool from the composition at the bottom: compile error,
//     MissingDependency<Aggregator, WorkerPool>;
//   - remove any entry from a component's keel::uses<...>: compile error at the d.get<T>()
//     call that uses it (every component uses everything it lists);
//   - call d.get<DeviceManager>() in Exporter's constructor: compile error, Exporter
//     doesn't list DeviceManager.
#include "keel.hpp"

#include <atomic>
#include <charconv>
#include <condition_variable>
#include <cstdio>
#include <exception>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

// --- CliArgs: the parsed command line -----------------------------------------
// Owned by main() and passed to the app (keel::external). A bad command line throws
// UsageError; main() reports it and exits with 2.
struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class CliArgs {
public:
    CliArgs(int argc, char** argv) {
        for (int i = 1; i < argc; ++i) {
            const std::string flag = argv[i];
            if (flag != "--config" && flag != "--rounds") throw UsageError("unknown argument: " + flag);
            if (i + 1 == argc) throw UsageError(flag + " needs a value");
            const std::string value = argv[++i];
            if (flag == "--config") configPath_ = value;
            if (flag == "--rounds") rounds_ = positive(flag, value);
        }
    }
    const std::string& configPath() const { return configPath_; }
    int rounds() const { return rounds_; }

private:
    static int positive(const std::string& flag, const std::string& value) {
        int n = 0;
        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), n);
        if (error != std::errc() || end != value.data() + value.size() || n <= 0) {
            throw UsageError(flag + " needs a positive number, not '" + value + "'");
        }
        return n;
    }

    std::string configPath_ = "telemetryd.conf";
    int rounds_ = 3;
};

// --- Config: settings loaded from the file CliArgs points to ------------------
class Config {
public:
    using dependencies = keel::uses<CliArgs>;
    explicit Config(dependencies d) : path_(d.get<CliArgs>().configPath()) {}

    const std::string& path() const { return path_; }
    const std::vector<std::string>& devices() const { return devices_; }
    int workers() const { return workers_; }
    const std::string& endpoint() const { return endpoint_; }

private:
    std::string path_;
    // A real agent parses the file at path_. Fixed values here.
    std::vector<std::string> devices_ = {"imu0", "gps0", "baro0"};
    int workers_ = 2;
    std::string endpoint_ = "collector.local:9000";
};

// --- Logger -------------------------------------------------------------------
class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies d) { info("logger up, config " + d.get<Config>().path()); }
    ~Logger() { info("logger down"); }

    void info(const std::string& message) const {
        std::lock_guard lock(mutex_);
        std::printf("[info] %s\n", message.c_str());
    }

private:
    mutable std::mutex mutex_;
};

// --- DeviceManager: open device handles (fake hardware) -----------------------
class DeviceManager {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit DeviceManager(dependencies d) : logger_(d.get<Logger>()), devices_(d.get<Config>().devices()) {
        for (const auto& name : devices_) logger_.info("opened " + name);
    }
    ~DeviceManager() {
        for (const auto& d : devices_) logger_.info("closed " + d);  // the Logger is still up
    }

    std::size_t count() const { return devices_.size(); }
    double read(std::size_t device) { return 10.0 * static_cast<double>(device + 1) + static_cast<double>(++reads_ % 3); }
    const std::string& name(std::size_t device) const { return devices_[device]; }

private:
    const Logger& logger_;
    std::vector<std::string> devices_;
    std::atomic<int> reads_{0};
};

// --- WorkerPool: threads ------------------------------------------------------
class WorkerPool {
public:
    using dependencies = keel::uses<Config, Logger>;
    explicit WorkerPool(dependencies d) : logger_(d.get<Logger>()) {
        const int n = d.get<Config>().workers();
        for (int i = 0; i < n; ++i) threads_.emplace_back([this] { work(); });
        logger_.info("worker pool up, " + std::to_string(n) + " threads");
    }
    ~WorkerPool() {
        {
            std::lock_guard lock(mutex_);
            done_ = true;
        }
        wake_.notify_all();
        for (auto& t : threads_) t.join();
        logger_.info("worker pool down");  // safe: Logger outlives us, keel guarantees it
    }

    std::future<double> submit(std::function<double()> task) {
        std::packaged_task<double()> job(std::move(task));
        auto result = job.get_future();
        {
            std::lock_guard lock(mutex_);
            queue_.push(std::move(job));
        }
        wake_.notify_one();
        return result;
    }

private:
    void work() {
        for (;;) {
            std::packaged_task<double()> job;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock, [this] { return done_ || !queue_.empty(); });
                if (done_ && queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop();
            }
            job();
        }
    }

    const Logger& logger_;
    std::vector<std::thread> threads_;
    std::queue<std::packaged_task<double()>> queue_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool done_ = false;
};

// --- Aggregator: business logic -----------------------------------------------
class Aggregator {
public:
    using dependencies = keel::uses<DeviceManager, WorkerPool, Logger>;
    explicit Aggregator(dependencies d) : devices_(d.get<DeviceManager>()), pool_(d.get<WorkerPool>()) {
        d.get<Logger>().info("aggregating " + std::to_string(devices_.count()) + " devices");
    }

    // Reads every device on the worker pool and returns the mean of this round.
    double collect() {
        std::vector<std::future<double>> reads;
        for (std::size_t d = 0; d < devices_.count(); ++d) {
            reads.push_back(pool_.submit([this, d] { return devices_.read(d); }));
        }
        double sum = 0;
        for (auto& r : reads) sum += r.get();
        ++rounds_;
        return sum / static_cast<double>(reads.size());
    }
    int rounds() const { return rounds_; }

private:
    DeviceManager& devices_;
    WorkerPool& pool_;
    int rounds_ = 0;
};

// --- Exporter: the top of the graph -------------------------------------------
class Exporter {
public:
    using dependencies = keel::uses<Aggregator, Config, CliArgs, Logger>;
    explicit Exporter(dependencies d)
        : aggregator_(d.get<Aggregator>()), logger_(d.get<Logger>()), endpoint_(d.get<Config>().endpoint()),
          rounds_(d.get<CliArgs>().rounds()) {}

    int run() {
        for (int i = 0; i < rounds_; ++i) {
            const double mean = aggregator_.collect();
            logger_.info("export to " + endpoint_ + ": mean=" + std::to_string(mean));
        }
        return 0;
    }

private:
    Aggregator& aggregator_;
    const Logger& logger_;
    std::string endpoint_;
    int rounds_;
};

// --- The composition root -----------------------------------------------------
// Every component of the application, in any order. keel checks the list at compile
// time and derives the construction order from the declared dependencies.
using Telemetryd = keel::app<
    keel::composition<keel::external<CliArgs>, Exporter, Aggregator, WorkerPool, DeviceManager, Logger, Config>>;

int main(int argc, char** argv) try {
    CliArgs args(argc, argv);  // throws UsageError
    return keel::run<Telemetryd>(&Exporter::run, args);
} catch (const UsageError& e) {
    std::fprintf(stderr, "telemetryd: %s\nusage: telemetryd [--config <file>] [--rounds <n>]\n", e.what());
    return 2;
} catch (const std::exception& e) {
    std::fprintf(stderr, "telemetryd: %s\n", e.what());
    return 1;
}
