// The storage of a composition: a slot per component, constructed explicitly, destroyed in reverse.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "type_list.hpp"

#include <new>
#include <type_traits>

namespace keel {

namespace detail {

template <class C, class... Args>
C construct(Args&... args) {
    if constexpr (std::is_constructible_v<C, Args&...>) {
        return C(args...);
    } else if constexpr (std::is_default_constructible_v<C>) {
        return C();
    } else {
        static_assert(alwaysFalse<C>,
                      "keel: a component must be constructible from compose()'s arguments or default-constructible");
    }
}

// Room for one C, which may never be constructed (a keel::Choice option that isn't picked).
template <class C>
class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    ~Slot() { destroy(); }

    template <class... Args>
    void build(Args&... args) {
        ::new (static_cast<void*>(bytes_)) C(construct<C>(args...));  // guaranteed elision: no move
        built_ = true;
    }
    void destroy() noexcept {
        if (!built_) return;
        built_ = false;
        get().~C();
    }
    bool built() const noexcept { return built_; }
    C& get() noexcept { return *std::launder(reinterpret_cast<C*>(bytes_)); }

private:
    alignas(C) unsigned char bytes_[sizeof(C)];
    bool built_ = false;
};

template <class List>
struct Storage;
template <class... Sorted>
struct Storage<TypeList<Sorted...>> : Slot<Sorted>... {
    Storage() = default;
    // In reverse order, before the slots' own destructors (which then do nothing).
    ~Storage() { destroyInReverse(static_cast<Slot<Sorted>&>(*this)...); }

    template <class T>
    Slot<T>& slot() noexcept {
        return static_cast<Slot<T>&>(*this);
    }
    template <class T>
    const Slot<T>& slot() const noexcept {
        return static_cast<const Slot<T>&>(*this);
    }
    template <class T>
    T& get() noexcept {
        return slot<T>().get();
    }

private:
    static void destroyInReverse() noexcept {}
    template <class First, class... Rest>
    static void destroyInReverse(First& first, Rest&... rest) noexcept {
        destroyInReverse(rest...);
        first.destroy();
    }
};

}  // namespace detail

}  // namespace keel
