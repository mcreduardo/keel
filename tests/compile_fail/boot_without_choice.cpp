// Must not compile: keel::Boot<...> without a choice; nothing reads Config before the rest.
#include <keel.hpp>

class Config : public keel::Component<> {};
class Server : public keel::Component<Config> {};

static_assert(!keel::isValid<keel::Boot<Config>, Server>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<keel::Boot<Config>, Server>();
}
