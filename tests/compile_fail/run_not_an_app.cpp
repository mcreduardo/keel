// Must not compile: keel::run<AppType> needs a keel::app<...>, and Cli is a component.
#include <keel.hpp>

struct Cli {};

int main() {
    return keel::run<Cli>([] { return 0; });
}
