// Must not compile: the app's stages list a type that isn't a stage.
#include <keel.hpp>

struct Config {};

using Parts = keel::composition<Config>;
using Lifecycle = keel::stages<keel::start_stop, Config>;
static_assert(!keel::is_valid<Parts, Lifecycle>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts, Lifecycle> app;
}
