#include <gtest/gtest.h>

#include <type_traits>
#include <utility>

#include "pointers/WeakPtr.hpp"
#include "test_helpers.hpp"

// Конструкторы и присваивания используют те же ограничения, что и ShrdPtr.
static_assert(std::is_nothrow_constructible_v<WeakPtr<int>, const ShrdPtr<int>&>);
static_assert(std::is_nothrow_copy_constructible_v<WeakPtr<int>>);
static_assert(std::is_nothrow_move_constructible_v<WeakPtr<int>>);
static_assert(std::is_nothrow_copy_assignable_v<WeakPtr<int>>);
static_assert(std::is_nothrow_move_assignable_v<WeakPtr<int>>);
static_assert(!std::is_constructible_v<WeakPtr<int>, int*>);
static_assert(!std::is_constructible_v<WeakPtr<int>, UnqPtr<int>&&>);

static_assert(std::is_convertible_v<const ShrdPtr<DerivedEntity>&, WeakPtr<BaseEntity>>);
static_assert(std::is_convertible_v<const WeakPtr<DerivedEntity>&, WeakPtr<BaseEntity>>);
static_assert(std::is_assignable_v<WeakPtr<BaseEntity>&, WeakPtr<DerivedEntity>&&>);
static_assert(std::is_convertible_v<const WeakPtr<int>&, WeakPtr<const int>>);
static_assert(!std::is_constructible_v<WeakPtr<DerivedEntity>, const WeakPtr<BaseEntity>&>);
static_assert(!std::is_constructible_v<WeakPtr<UnrelatedEntity>, const ShrdPtr<BaseEntity>&>);
static_assert(!std::is_constructible_v<WeakPtr<BaseEntity>, const ShrdPtr<PrivateDerivedEntity>&>);
static_assert(!std::is_constructible_v<WeakPtr<NonVirtualBase>, const ShrdPtr<NonVirtualDerived>&>);
static_assert(!std::is_assignable_v<WeakPtr<int>&, const WeakPtr<const int>&>);

static_assert(std::is_convertible_v<const ShrdPtr<int[]>&, WeakPtr<int[]>>);
static_assert(!std::is_constructible_v<WeakPtr<const int[]>, const ShrdPtr<int[]>&>);
static_assert(!std::is_constructible_v<WeakPtr<BaseEntity[]>, const WeakPtr<DerivedEntity[]>&>);
static_assert(!std::is_constructible_v<WeakPtr<int>, const ShrdPtr<int[]>&>);

namespace {

struct WeakListNode {
    explicit WeakListNode(int value) : tracker(value) {}

    InstanceTracker tracker;
    ShrdPtr<WeakListNode> next;
    WeakPtr<WeakListNode> previous;
};

struct VirtualDerivedEntity : virtual BaseEntity {};

struct SelfObservingNode {
    explicit SelfObservingNode(bool& expired_in_destructor)
        : expired_in_destructor(expired_in_destructor) {}

    ~SelfObservingNode() {
        expired_in_destructor = self.Expired() && !self.Lock();
    }

    WeakPtr<SelfObservingNode> self;
    bool& expired_in_destructor;
};

} // namespace

TEST(WeakPtrTest, EmptyPointersAreExpired) {
    WeakPtr<int> by_default;
    WeakPtr<int> from_null = nullptr;
    const ShrdPtr<int> empty_owner;
    WeakPtr<int> from_empty_owner = empty_owner;

    EXPECT_TRUE(by_default.Expired());
    EXPECT_TRUE(from_null.Expired());
    EXPECT_TRUE(from_empty_owner.Expired());
    EXPECT_EQ(from_empty_owner.UseCount(), 0u);
    EXPECT_FALSE(from_empty_owner.Lock());
}

TEST(WeakPtrTest, ObserversDoNotExtendObjectLifetime) {
    ASSERT_EQ(InstanceTracker::alive_count, 0);
    auto owner = MakeShrd<InstanceTracker>(42);
    WeakPtr<InstanceTracker> observer = owner;
    WeakPtr<InstanceTracker> copy = observer;

    EXPECT_FALSE(observer.Expired());
    EXPECT_EQ(observer.UseCount(), 1u);
    EXPECT_EQ(owner.UseCount(), 1u);

    owner.Reset();
    EXPECT_EQ(InstanceTracker::alive_count, 0);
    EXPECT_TRUE(observer.Expired());
    EXPECT_TRUE(copy.Expired());
    EXPECT_EQ(copy.UseCount(), 0u);
    EXPECT_FALSE(copy.Lock());
}

TEST(WeakPtrTest, LockSharesOwnershipAndKeepsObjectAlive) {
    ASSERT_EQ(InstanceTracker::alive_count, 0);
    auto owner = MakeShrd<InstanceTracker>(42);
    WeakPtr<InstanceTracker> observer = owner;

    auto locked = observer.Lock();
    ASSERT_TRUE(locked);
    EXPECT_EQ(locked.Get(), owner.Get());
    EXPECT_EQ(observer.UseCount(), 2u);

    owner.Reset();
    EXPECT_EQ(InstanceTracker::alive_count, 1);
    EXPECT_EQ(locked->value, 42);
    EXPECT_EQ(observer.UseCount(), 1u);

    locked.Reset();
    EXPECT_EQ(InstanceTracker::alive_count, 0);
    EXPECT_FALSE(observer.Lock());
}

TEST(WeakPtrTest, CopyMoveAndReset) {
    auto owner = MakeShrd<int>(11);
    WeakPtr<int> observer = owner;
    WeakPtr<int> copy;
    copy = observer;
    WeakPtr<int> moved(std::move(copy));
    EXPECT_TRUE(copy.Expired());

    WeakPtr<int> assigned;
    assigned = std::move(moved);
    EXPECT_TRUE(moved.Expired());
    observer.Reset();
    EXPECT_TRUE(observer.Expired());
    EXPECT_EQ(owner.UseCount(), 1u);
    EXPECT_EQ(assigned.Lock().Get(), owner.Get());

    assigned = nullptr;
    EXPECT_TRUE(assigned.Expired());
    EXPECT_EQ(owner.UseCount(), 1u);
}

TEST(WeakPtrTest, ReassigningAndSwappingChangeObservedObject) {
    auto first = MakeShrd<int>(1);
    auto second = MakeShrd<int>(2);
    WeakPtr<int> a = first;
    WeakPtr<int> b = second;

    using std::swap;
    swap(a, b);
    EXPECT_EQ(a.Lock().Get(), second.Get());
    EXPECT_EQ(b.Lock().Get(), first.Get());

    a = first;
    second.Reset();
    EXPECT_EQ(a.Lock().Get(), first.Get());
    EXPECT_EQ(first.UseCount(), 1u);
}

TEST(WeakPtrTest, ResettingOwnerDoesNotRetargetObserver) {
    auto owner = MakeShrd<int>(1);
    WeakPtr<int> old_observer = owner;
    owner.Reset(new int(2));

    EXPECT_TRUE(old_observer.Expired());
    EXPECT_FALSE(old_observer.Lock());
    EXPECT_EQ(*owner, 2);
    EXPECT_EQ(owner.UseCount(), 1u);
}

TEST(WeakPtrTest, DerivedAndConstConversions) {
    auto owner = MakeShrd<DerivedEntity>();
    WeakPtr<DerivedEntity> derived = owner;
    WeakPtr<BaseEntity> base_from_owner = owner;
    WeakPtr<const BaseEntity> base = derived;

    auto locked = base.Lock();
    ASSERT_TRUE(locked);
    EXPECT_EQ(locked.Get(), static_cast<const BaseEntity*>(owner.Get()));
    EXPECT_EQ(locked->GetName(), "DerivedEntity");
    EXPECT_EQ(base_from_owner.UseCount(), 2u);
}

TEST(WeakPtrTest, VirtualBaseConversionWhileAliveAndAfterExpiration) {
    auto owner = MakeShrd<VirtualDerivedEntity>();
    WeakPtr<VirtualDerivedEntity> derived = owner;
    WeakPtr<BaseEntity> base = derived;
    EXPECT_EQ(base.Lock().Get(), static_cast<BaseEntity*>(owner.Get()));

    owner.Reset();
    WeakPtr<BaseEntity> copied = derived;
    WeakPtr<BaseEntity> moved = std::move(derived);
    EXPECT_TRUE(copied.Expired());
    EXPECT_TRUE(moved.Expired());
    EXPECT_TRUE(derived.Expired());
    EXPECT_FALSE(moved.Lock());
}

TEST(WeakPtrTest, WeakBackLinkBreaksOwnershipCycle) {
    ASSERT_EQ(InstanceTracker::alive_count, 0);
    {
        auto first = MakeShrd<WeakListNode>(1);
        first->next = MakeShrd<WeakListNode>(2);
        first->next->previous = first;

        EXPECT_EQ(InstanceTracker::alive_count, 2);
        EXPECT_EQ(first.UseCount(), 1u);
        EXPECT_EQ(first->next->previous.Lock().Get(), first.Get());
    }
    EXPECT_EQ(InstanceTracker::alive_count, 0);
}

TEST(WeakPtrTest, LastWeakReferenceCanBeReleasedDuringObjectDestruction) {
    bool expired_in_destructor = false;
    auto owner = MakeShrd<SelfObservingNode>(expired_in_destructor);
    owner->self = owner;

    owner.Reset();

    EXPECT_TRUE(expired_in_destructor);
}

TEST(WeakPtrTest, ArrayLockKeepsAllElementsAlive) {
    ASSERT_EQ(InstanceTracker::alive_count, 0);
    auto owner = MakeShrd<InstanceTracker[]>(3);
    owner[1].value = 7;
    WeakPtr<InstanceTracker[]> observer = owner;

    auto locked = observer.Lock();
    ASSERT_TRUE(locked);
    EXPECT_EQ(locked.Get(), owner.Get());
    EXPECT_EQ(locked.UseCount(), 2u);
    owner.Reset();
    EXPECT_EQ(InstanceTracker::alive_count, 3);
    EXPECT_EQ(locked[1].value, 7);

    locked.Reset();
    EXPECT_EQ(InstanceTracker::alive_count, 0);
    EXPECT_TRUE(observer.Expired());
    EXPECT_FALSE(observer.Lock());
}
