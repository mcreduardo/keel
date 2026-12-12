// Must not compile: in a 150-component app listed backwards, Link<0> and Link<1> depend on
// each other, and every other link depends on them through the chain. The error names only
// the two (finding them must stay within the compiler's constexpr step limit).
#include <keel.hpp>

#include <cstddef>
#include <utility>

template <int N>
struct Link;

// Link<N> uses Link<N-1> ... Link<N-4>.
template <int N>
struct Uses {
    using type = keel::uses<Link<N - 1>, Link<N - 2>, Link<N - 3>, keel::optional<Link<N - 4>>>;
};
template <>
struct Uses<0> {
    using type = keel::uses<Link<1>>;
};
template <>
struct Uses<1> {
    using type = keel::uses<Link<0>>;
};
template <>
struct Uses<2> {
    using type = keel::uses<Link<1>, Link<0>>;
};
template <>
struct Uses<3> {
    using type = keel::uses<Link<2>, Link<1>, Link<0>>;
};

template <int N>
struct Link {
    using dependencies = typename Uses<N>::type;
    explicit Link(dependencies) {}
};

constexpr int appSize = 150;

template <std::size_t... Is>
auto reversedLinks(std::index_sequence<Is...>) -> keel::composition<Link<appSize - 1 - static_cast<int>(Is)>...>;
using Parts = decltype(reversedLinks(std::make_index_sequence<appSize>{}));
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
