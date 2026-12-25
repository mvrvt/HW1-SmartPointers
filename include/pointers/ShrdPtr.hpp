#pragma once

#include <cassert>     // assert
#include <concepts>    // std::convertible_to
#include <cstddef>     // std::size_t, std::nullptr_t
#include <type_traits> // std::is_array_v, std::is_unbounded_array_v
#include <utility>     // std::exchange, std::swap, std::forward

#include "UnqPtr.hpp"

template <typename T>
class WeakPtr;

namespace shrd_ptr_detail {

struct ControlBlock {
    unsigned long strong_count = 1;

    unsigned weak_count = 1;
};

inline void RemoveWeakRef(ControlBlock* control) noexcept {
    if (--control->weak_count == 0)
        delete control;
}

template <typename T>
void RemoveStrongRef(ControlBlock* control, typename UnqPtr<T>::Pointer ptr) noexcept {
    if (control == nullptr || --control->strong_count != 0)
        return;

    {
        UnqPtr<T> owner(ptr);
    }
    RemoveWeakRef(control);
}

} // namespace shrd_ptr_detail

// ========== ShrdPtr<T> - разделяемое владение одиночным объектом ==========
// Все владельцы и наблюдатели одного объекта используют общий блок управления.
template <typename T>
class ShrdPtr {
public:
    using ElementType = T;
    using Pointer = T*;

    ShrdPtr() noexcept = default;
    ShrdPtr(std::nullptr_t) noexcept : ptr_(nullptr), control_(nullptr) {}

    // Забираем объект у UnqPtr (подходит и UnqPtr<Derived> для ShrdPtr<Base>).
    // Сначала выделяем блок управления и только потом забираем объект: если new бросит
    // std::bad_alloc, объект останется в owner и не потеряется.
    template <typename U>
    requires std::convertible_to<U*, T*> && SafeUpcast<U, T>
    ShrdPtr(UnqPtr<U>&& owner) : ptr_(nullptr), control_(nullptr) {
        if (!owner)
            return;
        control_ = new shrd_ptr_detail::ControlBlock;
        ptr_ = owner.Release();
    }

    // Из сырого указателя: сначала отдаём его временному UnqPtr,
    // дальше сработает конструктор выше. Если выделение блока управления бросит исключение,
    // временный UnqPtr удалит объект - утечки нет.
    template <typename U>
    requires std::convertible_to<U*, T*> && SafeUpcast<U, T>
    explicit ShrdPtr(U* ptr) : ShrdPtr(UnqPtr<U>(ptr)) {}

    ShrdPtr(const ShrdPtr& other) noexcept : ptr_(other.ptr_), control_(other.control_) {
        AddRef();
    }

    ShrdPtr(ShrdPtr&& other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)),
          control_(std::exchange(other.control_, nullptr)) {}

    // Подтипизация: ShrdPtr<Derived> -> ShrdPtr<Base>, ShrdPtr<T> -> ShrdPtr<const T>
    template <typename U>
    requires std::convertible_to<U*, T*> && SafeUpcast<U, T>
    ShrdPtr(const ShrdPtr<U>& other) noexcept : ptr_(other.ptr_), control_(other.control_) {
        AddRef();
    }

    template <typename U>
    requires std::convertible_to<U*, T*> && SafeUpcast<U, T>
    ShrdPtr(ShrdPtr<U>&& other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)),
          control_(std::exchange(other.control_, nullptr)) {}

    ShrdPtr& operator=(ShrdPtr other) noexcept {
        Swap(other);
        return *this;
    }

    ~ShrdPtr() noexcept {
        shrd_ptr_detail::RemoveStrongRef<T>(control_, ptr_);
    }

    T& operator*() const noexcept {
        assert(ptr_ != nullptr && "Dereferencing empty ShrdPtr");
        return *ptr_;
    }

    T* operator->() const noexcept {
        assert(ptr_ != nullptr && "Member access through empty ShrdPtr");
        return ptr_;
    }

    T* Get() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    std::size_t UseCount() const noexcept {
        return control_ != nullptr ? control_->strong_count : 0;
    }

    // Перестать владеть объектом (он удалится, если мы были последними)
    void Reset(std::nullptr_t = nullptr) noexcept {
        ShrdPtr empty;
        Swap(empty);
    }

    template <typename U>
    requires std::convertible_to<U*, T*> && SafeUpcast<U, T>
    void Reset(U* ptr) {
        if (ptr == ptr_) // p.Reset(p.Get()) не должен создать второй счётчик
            return;
        ShrdPtr new_owner(ptr);
        Swap(new_owner);
    }

    void Swap(ShrdPtr& other) noexcept {
        std::swap(ptr_, other.ptr_);
        std::swap(control_, other.control_);
    }

    friend void swap(ShrdPtr& l, ShrdPtr& r) noexcept {
        l.Swap(r);
    }

    bool operator==(const ShrdPtr& other) const noexcept { return ptr_ == other.ptr_; }
    bool operator==(std::nullptr_t) const noexcept { return ptr_ == nullptr; }

private:
    // ShrdPtr<Base> читает private-поля ShrdPtr<Derived> в конструкторах подтипизации
    template <typename U>
    friend class ShrdPtr;
    template <typename U>
    friend class WeakPtr;

    void AddRef() noexcept {
        if (control_ != nullptr)
            ++control_->strong_count;
    }

    T* ptr_ = nullptr;
    shrd_ptr_detail::ControlBlock* control_ = nullptr;
};

// ========== ShrdPtr<T[]> - разделяемое владение динамическим массивом ==========
// Подтипизации нет (как и у UnqPtr<T[]>): ни Derived -> Base, ни T -> const T.
template <typename T>
class ShrdPtr<T[]> {
public:
    using ElementType = T;  // для ShrdPtr<int[]> это int, а не int[]
    using Pointer = T*;

    ShrdPtr() noexcept : ptr_(nullptr), control_(nullptr) {}
    ShrdPtr(std::nullptr_t) noexcept : ptr_(nullptr), control_(nullptr) {}

    ShrdPtr(UnqPtr<T[]>&& owner) : ptr_(nullptr), control_(nullptr) {
        if (!owner)
            return;
        control_ = new shrd_ptr_detail::ControlBlock;
        ptr_ = owner.Release();
    }

    // У массивов подтипизации нет: принимаем только T* (как у UnqPtr<T[]>)
    explicit ShrdPtr(T* ptr) : ShrdPtr(UnqPtr<T[]>(ptr)) {}

    template <typename U>
    ShrdPtr(U* ptr) = delete;  // Derived* и любой другой указатель - ошибка компиляции

    ShrdPtr(const ShrdPtr& other) noexcept : ptr_(other.ptr_), control_(other.control_) {
        AddRef();
    }

    ShrdPtr(ShrdPtr&& other) noexcept
        : ptr_(std::exchange(other.ptr_, nullptr)),
          control_(std::exchange(other.control_, nullptr)) {}

    ShrdPtr& operator=(ShrdPtr other) noexcept {
        Swap(other);
        return *this;
    }

    ~ShrdPtr() noexcept {
        shrd_ptr_detail::RemoveStrongRef<T[]>(control_, ptr_);
    }

    // Границы не проверяются: размер массива ShrdPtr неизвестен
    T& operator[](std::size_t index) const noexcept {
        assert(ptr_ != nullptr && "Indexing empty ShrdPtr");
        return ptr_[index];
    }

    T* Get() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    std::size_t UseCount() const noexcept {
        return control_ != nullptr ? control_->strong_count : 0;
    }

    // Reset() и Reset(nullptr) - перестать владеть массивом
    void Reset(std::nullptr_t = nullptr) noexcept {
        ShrdPtr empty;
        Swap(empty);
    }

    // Стать единственным владельцем нового массива ptr
    void Reset(T* ptr) {
        if (ptr == ptr_) // p.Reset(p.Get()) не должен создать второй счётчик
            return;
        ShrdPtr new_owner(ptr);
        Swap(new_owner);
    }

    template <typename U>
    void Reset(U* ptr) = delete;  // только T*

    void Swap(ShrdPtr& other) noexcept {
        std::swap(ptr_, other.ptr_);
        std::swap(control_, other.control_);
    }

    friend void swap(ShrdPtr& l, ShrdPtr& r) noexcept {
        l.Swap(r);
    }

    bool operator==(const ShrdPtr& other) const noexcept { return ptr_ == other.ptr_; }
    bool operator==(std::nullptr_t) const noexcept { return ptr_ == nullptr; }

private:
    friend class WeakPtr<T[]>;

    void AddRef() noexcept {
        if (control_ != nullptr)
            ++control_->strong_count;
    }

    T* ptr_ = nullptr;
    shrd_ptr_detail::ControlBlock* control_ = nullptr;
};

// Фабричные функции (аналог std::make_shared)
template <typename T, typename ... Args>
requires (!std::is_array_v<T>)
[[nodiscard]] ShrdPtr<T> MakeShrd(Args&&... args) {
    return ShrdPtr<T>(MakeUnq<T>(std::forward<Args>(args)...));
}

// MakeShrd<int[]>(n): массив из n элементов, заполненных нулями / конструктором по умолчанию
template <typename T>
requires std::is_unbounded_array_v<T>
[[nodiscard]] ShrdPtr<T> MakeShrd(std::size_t size) {
    return ShrdPtr<T>(MakeUnq<T>(size));
}
