// Must not compile: keel::after<Metrics> would order nothing, since PrometheusMetrics
// derives from Metrics without declaring it in keel::implements<...>.
#include <keel.hpp>

struct Metrics {
    virtual ~Metrics() = default;
};
struct PrometheusMetrics : Metrics {};
struct Server {
    using ordering = keel::after<Metrics>;
};

using Parts = keel::composition<Server, PrometheusMetrics>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
