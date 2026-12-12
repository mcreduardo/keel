// Must not compile: Server needs a Metrics, and PrometheusMetrics derives from Metrics
// without declaring it in keel::implements<...>.
#include <keel.hpp>

struct Metrics {
    virtual ~Metrics() = default;
};
struct PrometheusMetrics : Metrics {};
struct Server {
    using dependencies = keel::uses<Metrics>;
    explicit Server(dependencies) {}
};

using Parts = keel::composition<Server, PrometheusMetrics>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
