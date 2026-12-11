// Must not compile: the destructor is the component's deinit, so it must not throw.
#include <keel.hpp>

class Logger : public keel::Component<> {
public:
    ~Logger() noexcept(false) {}
};

static_assert(keel::isValid<Logger>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<Logger>();
}
