// Must not compile: Writer requires a Sink, and its one provider is in an option that may
// not be picked.
#include <keel.hpp>

struct Sink {
    virtual ~Sink() = default;
};
struct Config {};
struct FileSink : Sink {
    using provides = keel::implements<Sink>;
};
struct Sinks : keel::choice<FileSink, keel::none> {
    static selection choose(const Config&) { return select<FileSink>(); }
};
struct Writer {
    using dependencies = keel::uses<Sink>;
    explicit Writer(dependencies) {}
};

using Parts = keel::composition<keel::boot<Config>, Writer, Sinks>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
