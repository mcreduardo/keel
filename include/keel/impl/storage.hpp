// The storage of an app: a slot per component, constructed explicitly, destroyed in reverse.
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Eduardo Rocha
#pragma once

#include "type_list.hpp"

#include <new>
#include <utility>

namespace keel {

namespace detail {

// Room for one C, which may never be constructed (a keel::choice option that isn't picked), and
// Extra: what keel owns on C's behalf (the arrays behind its keel::all<I> spans).
template <class C, class Extra>
class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    ~Slot() { destroy(); }

    // make() returns a C: guaranteed elision constructs it in place, no move.
    template <class Make>
    void build(Make&& make) {
        ::new (static_cast<void*>(bytes_)) C(std::forward<Make>(make)());
        built_ = true;
    }
    void destroy() noexcept {
        if (!built_) return;
        built_ = false;
        get().~C();
    }
    bool built() const noexcept { return built_; }
    C& get() noexcept { return *std::launder(reinterpret_cast<C*>(bytes_)); }
    Extra& extra() noexcept { return extra_; }

private:
    alignas(C) unsigned char bytes_[sizeof(C)];
    bool built_ = false;
    Extra extra_{};
};

// A keel::external<T>: the caller's object.
template <class T>
class ExternalSlot {
public:
    void bind(T& object) noexcept { object_ = &object; }
    void destroy() noexcept {}
    bool built() const noexcept { return object_ != nullptr; }
    T& get() noexcept { return *object_; }

private:
    T* object_ = nullptr;
};

template <class... Slots>
struct Storage : Slots... {
    Storage() = default;
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;
    // In reverse order, before the slots' own destructors (which then do nothing).
    ~Storage() { destroyInReverse(static_cast<Slots&>(*this)...); }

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
