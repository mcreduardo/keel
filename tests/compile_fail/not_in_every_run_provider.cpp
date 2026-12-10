// Must not compile: Writer requires a Sink, and its one provider is in an option that may
// not be picked.
#include <keel.hpp>

struct Sink {
    virtual ~Sink() = default;
};

class Config : public keel::Component<> {};
class FileSink : public keel::Component<>, public keel::Provides<Sink>, public Sink {};
struct Sinks : keel::Choice<FileSink, keel::None> {
    static Pick choose(const Config&) { return pick<FileSink>(); }
};
class Writer : public keel::Component<Sink> {};

static_assert(!keel::isValid<keel::Boot<Config>, Writer, Sinks>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Writer, Sinks>();
}
