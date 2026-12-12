// Must not compile: keel::app takes a keel::composition<...>, not the components themselves.
#include <keel.hpp>

struct Logger {};

int main() {
    keel::app<Logger> app;
}
