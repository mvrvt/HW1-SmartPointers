#pragma once

#include <concepts>    // std::convertible_to
#include <cstddef>     // std::size_t, std::nullptr_t
#include <type_traits> // std::is_same_v, std::is_array_v
#include <utility>     // std::exchange, std::swap

#include "ShrdPtr.hpp"

namespace shrd_ptr_detail {

template <typename U, typename T>
concept WeakPtrCompatible = std::is_same_v<U, T>
    || (!std::is_array_v<U> && !std::is_array_v<T>
        && std::convertible_to<U*, T*> && SafeUpcast<U, T>);

} // namespace shrd_ptr_detail

// ========== WeakPtr<T> и WeakPtr<T[]> - наблюдение за объектом или массивом ==========
template <typename T>
class WeakPtr {
public:
    using ElementType = typename ShrdPtr<T>::ElementType;
    using Pointer = typename ShrdPtr<T>::Pointer;

    WeakPtr() noexcept = default;
    WeakPtr(std::nullptr_t) noexcept {}

    template <typename U>
    requires shrd_ptr_detail::WeakPtrCompatible<U, T>
    WeakPtr(const ShrdPtr<U>& owner) noexcept;

    WeakPtr(const WeakPtr& other) noexcept;
    WeakPtr(WeakPtr&& other) noexcept;

    template <typename U>
    requires shrd_ptr_detail::WeakPtrCompatible<U, T>
    WeakPtr(const WeakPtr<U>& other) noexcept;

    template <typename U>
    requires shrd_ptr_detail::WeakPtrCompatible<U, T>
    WeakPtr(WeakPtr<U>&& other) noexcept;

    WeakPtr& operator=(WeakPtr other) noexcept;
    ~WeakPtr() noexcept;

    [[nodiscard]] unsigned long UseCount() const noexcept;
    [[nodiscard]] bool Expired() const noexcept;
    [[nodiscard]] ShrdPtr<T> Lock() const noexcept;

    void Reset(std::nullptr_t = nullptr) noexcept;
    void Swap(WeakPtr& other) noexcept;

    friend void swap(WeakPtr& l, WeakPtr& r) noexcept {
        l.Swap(r);
    }

private:
    template <typename U>
    friend class WeakPtr;

    void AddRef() noexcept;

    Pointer ptr_ = nullptr;
    shrd_ptr_detail::ControlBlock* control_ = nullptr;
};

#include "WeakPtr.tpp"
