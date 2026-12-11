// Must not compile: keel::AsyncInit is a base class, not a dependency to look up.
#include <keel.hpp>

class Database : public keel::Component<>, public keel::AsyncInit {
public:
    Database() { getComponent<keel::AsyncInit>(); }
};

static_assert(keel::isValid<Database>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<Database>();
}
