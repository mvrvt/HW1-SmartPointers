template <typename T>
template <typename U>
requires shrd_ptr_detail::WeakPtrCompatible<U, T>
WeakPtr<T>::WeakPtr(const ShrdPtr<U>& owner) noexcept
    : ptr_(owner.ptr_), control_(owner.control_) {
    AddRef();
}

template <typename T>
WeakPtr<T>::WeakPtr(const WeakPtr& other) noexcept
    : ptr_(other.ptr_), control_(other.control_) {
    AddRef();
}

template <typename T>
WeakPtr<T>::WeakPtr(WeakPtr&& other) noexcept
    : ptr_(std::exchange(other.ptr_, nullptr)),
      control_(std::exchange(other.control_, nullptr)) {}

template <typename T>
template <typename U>
requires shrd_ptr_detail::WeakPtrCompatible<U, T>
WeakPtr<T>::WeakPtr(const WeakPtr<U>& other) noexcept
    : ptr_(other.Expired() ? nullptr : other.ptr_), control_(other.control_) {
    AddRef();
}

template <typename T>
template <typename U>
requires shrd_ptr_detail::WeakPtrCompatible<U, T>
WeakPtr<T>::WeakPtr(WeakPtr<U>&& other) noexcept
    : ptr_(other.Expired() ? nullptr : other.ptr_),
      control_(std::exchange(other.control_, nullptr)) {
    other.ptr_ = nullptr;
}

template <typename T>
WeakPtr<T>& WeakPtr<T>::operator=(WeakPtr other) noexcept {
    Swap(other);
    return *this;
}

template <typename T>
WeakPtr<T>::~WeakPtr() noexcept {
    if (control_ != nullptr)
        shrd_ptr_detail::RemoveWeakRef(control_);
}

template <typename T>
unsigned long WeakPtr<T>::UseCount() const noexcept {
    return control_ != nullptr ? control_->strong_count : 0;
}

template <typename T>
bool WeakPtr<T>::Expired() const noexcept {
    return UseCount() == 0;
}

template <typename T>
ShrdPtr<T> WeakPtr<T>::Lock() const noexcept {
    ShrdPtr<T> owner;
    if (!Expired()) {
        owner.ptr_ = ptr_;
        owner.control_ = control_;
        owner.AddRef();
    }
    return owner;
}

template <typename T>
void WeakPtr<T>::Reset(std::nullptr_t) noexcept {
    WeakPtr empty;
    Swap(empty);
}

template <typename T>
void WeakPtr<T>::Swap(WeakPtr& other) noexcept {
    std::swap(ptr_, other.ptr_);
    std::swap(control_, other.control_);
}

template <typename T>
void WeakPtr<T>::AddRef() noexcept {
    if (control_ != nullptr)
        ++control_->weak_count;
}
