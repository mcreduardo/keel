// named: two instances of one class, each a component of its own.
//
// keel finds components by type, so one Uart class can be composed once. keel::named<Uart,
// "gps"> is a distinct subclass per name: Uart takes the name as a second constructor
// argument and reads its own section of the configuration. Dependents name the instance
// they want by its type.
//
// Build: c++ -std=c++20 -I.. named.cpp -o named     (Linux: add -pthread)
// Run:   ./named

#include "keel.hpp"

#include <cstdio>
#include <exception>
#include <map>
#include <string>
#include <string_view>

class Config {
public:
    std::string get(const std::string& key) const { return values_.at(key); }

private:
    // A real program reads a file.
    std::map<std::string, std::string> values_ = {{"gps.port", "/dev/ttyS1"}, {"gps.baud", "9600"},
                                                  {"radio.port", "/dev/ttyS2"}, {"radio.baud", "57600"}};
};

// A serial port. The instance name selects its configuration section.
class Uart {
public:
    using dependencies = keel::uses<Config>;
    Uart(dependencies d, std::string_view instance)
        : port_(d.get<Config>().get(std::string(instance) + ".port")),
          baud_(std::stoi(d.get<Config>().get(std::string(instance) + ".baud"))) {
        std::printf("  open %s at %d baud (%.*s)\n", port_.c_str(), baud_, static_cast<int>(instance.size()),
                    instance.data());
    }
    const std::string& port() const { return port_; }

private:
    std::string port_;
    int baud_;
};

using GpsUart = keel::named<Uart, "gps">;
using RadioUart = keel::named<Uart, "radio">;

class GpsReceiver {
public:
    using dependencies = keel::uses<GpsUart>;
    explicit GpsReceiver(dependencies d) : uart_(d.get<GpsUart>()) {}
    void report() const { std::printf("  gps on %s\n", uart_.port().c_str()); }

private:
    const Uart& uart_;
};

class RadioModem {
public:
    using dependencies = keel::uses<RadioUart>;
    explicit RadioModem(dependencies d) : uart_(d.get<RadioUart>()) {}
    void report() const { std::printf("  radio on %s\n", uart_.port().c_str()); }

private:
    const Uart& uart_;
};

using Drone = keel::app<keel::composition<GpsReceiver, RadioModem, GpsUart, RadioUart, Config>>;

int main() try {
    Drone drone;
    drone.run([](Drone& d) {
        d.get<GpsReceiver>().report();
        d.get<RadioModem>().report();
    });
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
