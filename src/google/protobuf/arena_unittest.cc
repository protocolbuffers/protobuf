// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/arena.h"

#include <time.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>  // IWYU pragma: keep for operator new
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/base/attributes.h"
#include "absl/base/config.h"
#include "absl/container/flat_hash_set.h"
#include "absl/hash/hash_testing.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/string_view.h"
#include "absl/synchronization/barrier.h"
#include "google/protobuf/arena_alloc_result.h"
#include "google/protobuf/arena_allocation_policy.h"
#include "google/protobuf/arena_cleanup.h"
#include "google/protobuf/arena_seed.h"
#include "google/protobuf/arena_test_util.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/extension_set.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/memory_align.h"
#include "google/protobuf/message.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/port.h"
#include "google/protobuf/private_access.h"
#include "google/protobuf/repeated_field.h"
#include "google/protobuf/repeated_ptr_field.h"
#include "google/protobuf/test_util.h"
#include "google/protobuf/testing/protobuf_test.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/unittest_arena.pb.h"
#include "google/protobuf/unittest_import.pb.h"
#include "google/protobuf/unknown_field_set.h"
#include "google/protobuf/wire_format_lite.h"

#include "absl/synchronization/mutex.h"

// Must be included last
#include "google/protobuf/port_def.inc"

using proto2_arena_unittest::ArenaMessage;
using proto2_unittest::NestedTestAllTypes;
using proto2_unittest::TestAllExtensions;
using proto2_unittest::TestAllTypes;
using proto2_unittest::TestEmptyMessage;
using proto2_unittest::TestOneof2;
using proto2_unittest::TestRepeatedString;
using ::testing::AnyOf;
using ::testing::ElementsAre;
using ::testing::ElementsAreArray;
using ::testing::Ge;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using ::testing::Optional;
using ::testing::Pointee;

namespace google {
namespace protobuf {

namespace {

// Align n to next multiple of 8
constexpr uint64_t Align8(uint64_t n) { return (n + 7) & -8; }

}  // namespace


class Notifier {
 public:
  Notifier() : count_(0) {}
  void Notify() { count_++; }
  int GetCount() { return count_; }

 private:
  int count_;
};

class SimpleDataType {
 public:
  SimpleDataType() : notifier_(nullptr) {}
  void SetNotifier(Notifier* notifier) { notifier_ = notifier; }
  virtual ~SimpleDataType() {
    if (notifier_ != nullptr) {
      notifier_->Notify();
    }
  };

 private:
  Notifier* notifier_;
};

// A simple class that does not allow copying and so cannot be used as a
// parameter type without "const &".
class PleaseDontCopyMe {
 public:
  explicit PleaseDontCopyMe(int value) : value_(value) {}
  PleaseDontCopyMe(const PleaseDontCopyMe&) = delete;
  PleaseDontCopyMe& operator=(const PleaseDontCopyMe&) = delete;

  int value() const { return value_; }

 private:
  int value_;
};

// A class that takes four different types as constructor arguments.
class MustBeConstructedWithOneThroughFour {
 public:
  MustBeConstructedWithOneThroughFour(int one, const char* two,
                                      const std::string& three,
                                      const PleaseDontCopyMe* four)
      : one_(one), two_(two), three_(three), four_(four) {}
  MustBeConstructedWithOneThroughFour(
      const MustBeConstructedWithOneThroughFour&) = delete;
  MustBeConstructedWithOneThroughFour& operator=(
      const MustBeConstructedWithOneThroughFour&) = delete;

  int one_;
  const char* const two_;
  std::string three_;
  const PleaseDontCopyMe* four_;
};

// A class that takes eight different types as constructor arguments.
class MustBeConstructedWithOneThroughEight {
 public:
  MustBeConstructedWithOneThroughEight(int one, const char* two,
                                       const std::string& three,
                                       const PleaseDontCopyMe* four, int five,
                                       const char* six,
                                       const std::string& seven,
                                       const std::string& eight)
      : one_(one),
        two_(two),
        three_(three),
        four_(four),
        five_(five),
        six_(six),
        seven_(seven),
        eight_(eight) {}
  MustBeConstructedWithOneThroughEight(
      const MustBeConstructedWithOneThroughEight&) = delete;
  MustBeConstructedWithOneThroughEight& operator=(
      const MustBeConstructedWithOneThroughEight&) = delete;

  int one_;
  const char* const two_;
  std::string three_;
  const PleaseDontCopyMe* four_;
  int five_;
  const char* const six_;
  std::string seven_;
  std::string eight_;
};

class ArenaTest : public ::testing::Test {
 protected:
  ArenaTest() : arena_(std::make_unique<Arena>()) {}

  template <typename... Args>
  void ResetArena(Args&&... args) {
    arena_ = std::make_unique<Arena>(std::forward<Args>(args)...);
    arena_message_ = nullptr;
  }

  Arena* arena() { return arena_.get(); }

  const MessageLite& arena_message() {
    if (arena_message_ == nullptr) {
      arena_message_ = Arena::Create<TestEmptyMessage>(arena_.get());
    }
    return *arena_message_;
  }

 private:
  std::unique_ptr<Arena> arena_;
  proto2_unittest::TestEmptyMessage* arena_message_ = nullptr;
};

TEST_F(ArenaTest, ArenaConstructable) {
  EXPECT_TRUE(Arena::is_arena_constructable<TestAllTypes>::type::value);
  EXPECT_TRUE(Arena::is_arena_constructable<const TestAllTypes>::type::value);
  EXPECT_FALSE(Arena::is_arena_constructable<Arena>::type::value);
}

TEST_F(ArenaTest, DestructorSkippable) {
  EXPECT_TRUE(Arena::is_destructor_skippable<TestAllTypes>::type::value);
  EXPECT_TRUE(Arena::is_destructor_skippable<const TestAllTypes>::type::value);
  EXPECT_FALSE(Arena::is_destructor_skippable<Arena>::type::value);
}

template <int>
struct EmptyBase {};
struct ArenaCtorBase {
  using InternalArenaConstructable_ = void;
};
struct ArenaDtorBase {
  using DestructorSkippable_ = void;
};

template <bool arena_ctor, bool arena_dtor>
void TestCtorAndDtorTraits(std::vector<absl::string_view> def,
                           std::vector<absl::string_view> copy,
                           std::vector<absl::string_view> with_int) {
  static auto& actions = *new std::vector<absl::string_view>;
  struct TraitsProber
      : std::conditional_t<arena_ctor, ArenaCtorBase, EmptyBase<0>>,
        std::conditional_t<arena_dtor, ArenaDtorBase, EmptyBase<1>> {
    TraitsProber() { actions.push_back("()"); }
    TraitsProber(const TraitsProber&) { actions.push_back("(const T&)"); }
    explicit TraitsProber(int) { actions.push_back("(int)"); }
    explicit TraitsProber(Arena* arena) { actions.push_back("(Arena)"); }
    TraitsProber(Arena* arena, const TraitsProber&) {
      actions.push_back("(Arena, const T&)");
    }
    TraitsProber(Arena* arena, int) { actions.push_back("(Arena, int)"); }
    ~TraitsProber() { actions.push_back("~()"); }
  };

  static_assert(
      !arena_ctor || Arena::is_arena_constructable<TraitsProber>::value, "");
  static_assert(
      !arena_dtor || Arena::is_destructor_skippable<TraitsProber>::value, "");

  {
    actions.clear();
    Arena arena;
    (void)Arena::Create<TraitsProber>(&arena);
  }
  EXPECT_THAT(actions, ElementsAreArray(def));

  const TraitsProber p;
  {
    actions.clear();
    Arena arena;
    EXPECT_NE(Arena::Create<TraitsProber>(&arena, p), nullptr);
  }
  EXPECT_THAT(actions, ElementsAreArray(copy));

  {
    actions.clear();
    Arena arena;
    EXPECT_NE(Arena::Create<TraitsProber>(&arena, 17), nullptr);
  }
  EXPECT_THAT(actions, ElementsAreArray(with_int));
}

TEST_F(ArenaTest, ZeroAllocDoesNotReturnNull) {
  EXPECT_NE(arena()->AllocateAligned(0), nullptr);
  // Try again after allocating some memory.
  (void)arena()->AllocateAligned(10000);
  EXPECT_NE(arena()->AllocateAligned(0), nullptr);
}

TEST_F(ArenaTest, AllConstructibleAndDestructibleCombinationsWorkCorrectly) {
  TestCtorAndDtorTraits<false, false>({"()", "~()"}, {"(const T&)", "~()"},
                                      {"(int)", "~()"});
  // Even if the object is not arena constructible, the destructor can be
  // skipped if marked as skippable.
  TestCtorAndDtorTraits<false, true>({"()"}, {"(const T&)"}, {"(int)"});

  // Some types are arena constructible but we can't skip the destructor. Those
  // are constructed with an arena but still destroyed.
  TestCtorAndDtorTraits<true, false>({"(Arena)", "~()"},
                                     {"(Arena, const T&)", "~()"},
                                     {"(Arena, int)", "~()"});
  TestCtorAndDtorTraits<true, true>({"(Arena)"}, {"(Arena, const T&)"},
                                    {"(Arena, int)"});
}

TEST_F(ArenaTest, BasicCreate) {
  EXPECT_TRUE(Arena::Create<int32_t>(arena()) != nullptr);
  EXPECT_TRUE(Arena::Create<int64_t>(arena()) != nullptr);
  EXPECT_TRUE(Arena::Create<float>(arena()) != nullptr);
  EXPECT_TRUE(Arena::Create<double>(arena()) != nullptr);
  EXPECT_TRUE(Arena::Create<std::string>(arena()) != nullptr);
  arena()->Own(new int32_t);
  arena()->Own(new int64_t);
  arena()->Own(new float);
  arena()->Own(new double);
  arena()->Own(new std::string);
  arena()->Own<int>(nullptr);
  Notifier notifier;
  SimpleDataType* data = Arena::Create<SimpleDataType>(arena());
  data->SetNotifier(&notifier);
  data = new SimpleDataType;
  data->SetNotifier(&notifier);
  arena()->Own(data);
  arena()->Reset();
  EXPECT_EQ(2, notifier.GetCount());
}

TEST_F(ArenaTest, CreateAndConstCopy) {
  const std::string s("foo");
  const std::string* s_copy = Arena::Create<std::string>(arena(), s);
  EXPECT_TRUE(s_copy != nullptr);
  EXPECT_EQ("foo", s);
  EXPECT_EQ("foo", *s_copy);
}

TEST_F(ArenaTest, CreateAndNonConstCopy) {
  std::string s("foo");
  const std::string* s_copy = Arena::Create<std::string>(arena(), s);
  EXPECT_TRUE(s_copy != nullptr);
  EXPECT_EQ("foo", s);
  EXPECT_EQ("foo", *s_copy);
}

TEST_F(ArenaTest, CreateAndMove) {
  std::string s("foo");
  const std::string* s_move = Arena::Create<std::string>(arena(), std::move(s));
  EXPECT_TRUE(s_move != nullptr);
  EXPECT_TRUE(s.empty());  // NOLINT
  EXPECT_EQ("foo", *s_move);
}

TEST_F(ArenaTest, CreateWithFourConstructorArguments) {
  const std::string three("3");
  const PleaseDontCopyMe four(4);
  const MustBeConstructedWithOneThroughFour* new_object =
      Arena::Create<MustBeConstructedWithOneThroughFour>(arena(), 1, "2", three,
                                                         &four);
  EXPECT_TRUE(new_object != nullptr);
  ASSERT_EQ(1, new_object->one_);
  ASSERT_STREQ("2", new_object->two_);
  ASSERT_EQ("3", new_object->three_);
  ASSERT_EQ(4, new_object->four_->value());
}

TEST_F(ArenaTest, CreateWithEightConstructorArguments) {
  const std::string three("3");
  const PleaseDontCopyMe four(4);
  const std::string seven("7");
  const std::string eight("8");
  const MustBeConstructedWithOneThroughEight* new_object =
      Arena::Create<MustBeConstructedWithOneThroughEight>(
          arena(), 1, "2", three, &four, 5, "6", seven, eight);
  EXPECT_TRUE(new_object != nullptr);
  ASSERT_EQ(1, new_object->one_);
  ASSERT_STREQ("2", new_object->two_);
  ASSERT_EQ("3", new_object->three_);
  ASSERT_EQ(4, new_object->four_->value());
  ASSERT_EQ(5, new_object->five_);
  ASSERT_STREQ("6", new_object->six_);
  ASSERT_EQ("7", new_object->seven_);
  ASSERT_EQ("8", new_object->eight_);
}

class PleaseMoveMe {
 public:
  explicit PleaseMoveMe(const std::string& value) : value_(value) {}
  PleaseMoveMe(PleaseMoveMe&&) = default;
  PleaseMoveMe(const PleaseMoveMe&) = delete;

  const std::string& value() const { return value_; }

 private:
  std::string value_;
};

TEST_F(ArenaTest, CreateWithMoveArguments) {
  PleaseMoveMe one("1");
  const PleaseMoveMe* new_object =
      Arena::Create<PleaseMoveMe>(arena(), std::move(one));
  EXPECT_TRUE(new_object);
  ASSERT_EQ("1", new_object->value());
}

TEST_F(ArenaTest, InitialBlockTooSmall) {
  // Construct a small blocks of memory to be used by the arena allocator; then,
  // allocate an object which will not fit in the initial block.
  for (uint32_t size = 0; size <= internal::SerialArena::kBlockHeaderSize + 32;
       size++) {
    std::vector<char> arena_block(size);
    ArenaOptions options;
    options.initial_block = arena_block.data();
    options.initial_block_size = arena_block.size();

    // Try sometimes with non-default block sizes so that we exercise paths
    // with and without ArenaImpl::Options.
    if ((size % 2) != 0) {
      options.start_block_size += 8;
    }

    Arena arena(options);

    char* p = Arena::CreateArray<char>(&arena, 96);
    uintptr_t allocation = reinterpret_cast<uintptr_t>(p);

    // Ensure that the arena allocator did not return memory pointing into the
    // initial block of memory.
    uintptr_t arena_start = reinterpret_cast<uintptr_t>(arena_block.data());
    uintptr_t arena_end = arena_start + arena_block.size();
    EXPECT_FALSE(allocation >= arena_start && allocation < arena_end);

    // Write to the memory we allocated; this should (but is not guaranteed to)
    // trigger a check for heap corruption if the object was allocated from the
    // initially-provided block.
    memset(p, '\0', 96);
  }
}

TEST_F(ArenaTest, InitialBlockConstructorNullBlock) {
  Arena arena(nullptr, 1024);
  EXPECT_EQ(arena.SpaceAllocated(), 0);
  EXPECT_EQ(arena.Reset(), 0);
  EXPECT_NE(Arena::CreateArray<char>(&arena, 16), nullptr);
}

PB_TEST_F(ArenaTest, InitialBlockConstructorEdgeCases) {
  static constexpr size_t kHeaderSize =
      internal::ArenaSeedPolicy::kArenaPtrSize +
      internal::SerialArena::kBlockHeaderSize;
  const size_t size =
      PB_TEST_CHOOSE_VALUE(testing::Range<size_t>(0, kHeaderSize + 17), "size");
  alignas(8) char arena_block[kHeaderSize + 16];
  Arena arena(arena_block, size);
  uintptr_t arena_start = reinterpret_cast<uintptr_t>(arena_block);
  uintptr_t arena_end = arena_start + sizeof(arena_block);

  if (size <= kHeaderSize) {
    EXPECT_EQ(arena.SpaceAllocated(), 0);
    EXPECT_EQ(arena.Reset(), 0);
  } else {
    EXPECT_EQ(arena.SpaceAllocated(), size);
    EXPECT_EQ(arena.Reset(), size);
    if (size >= kHeaderSize + 8) {
      char* small = Arena::CreateArray<char>(&arena, 8);
      uintptr_t small_addr = reinterpret_cast<uintptr_t>(small);
      EXPECT_GE(small_addr, arena_start);
      EXPECT_LT(small_addr, arena_start + size);
    }
  }

  char* p = Arena::CreateArray<char>(&arena, 96);
  uintptr_t allocation = reinterpret_cast<uintptr_t>(p);
  EXPECT_FALSE(allocation >= arena_start && allocation < arena_end);
  memset(p, '\0', 96);
}

TEST(TaggedAllocationPolicyPtr, PreservesTagsWhenPolicyChanges) {
  alignas(8) unsigned char storage[2 * sizeof(internal::AllocationPolicy)];
  auto* first = reinterpret_cast<internal::AllocationPolicy*>(storage);
  auto* second = reinterpret_cast<internal::AllocationPolicy*>(
      storage + sizeof(internal::AllocationPolicy));

  internal::TaggedAllocationPolicyPtr tagged;
  EXPECT_FALSE(tagged.has_policy());

  tagged.set_policy(first);
  tagged.set_is_user_owned_initial_block(true);
  EXPECT_TRUE(tagged.has_policy());
  EXPECT_EQ(tagged.get(), first);
  EXPECT_TRUE(tagged.is_user_owned_initial_block());

  const uintptr_t tags_before = tagged.get_tags();
  tagged.set_policy(second);

  EXPECT_EQ(tagged.get(), second);
  EXPECT_EQ(tagged.get_tags(), tags_before);
  EXPECT_TRUE(tagged.is_user_owned_initial_block());

  tagged.set_is_user_owned_initial_block(false);
  EXPECT_EQ(tagged.get(), second);
  EXPECT_FALSE(tagged.is_user_owned_initial_block());
}

TEST_F(ArenaTest, CreateDestroy) {
  TestAllTypes original;
  TestUtil::SetAllFields(&original);

  // Test memory leak.
  TestAllTypes* heap_message = Arena::Create<TestAllTypes>(nullptr);
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());

  *heap_message = original;
  *arena_message = original;

  Arena::Destroy(heap_message);
  Arena::Destroy(arena_message);

  // The arena message should still exist.
  EXPECT_EQ(strlen(original.optional_string().c_str()),
            strlen(arena_message->optional_string().c_str()));
}

TEST_F(ArenaTest, MoveCtorOnArena) {
  // Allocate everything from one initial block aligned to its own size. With
  // arena seeding, the block's seed then covers the whole block, so no message
  // needs an `Arena*` seed of its own.
  internal::SelfAlignedBlock<64 * 1024> block;
  Arena arena(block.data(), block.size());
  ASSERT_EQ(arena.SpaceUsed(), 0);

  auto* original = Arena::Create<NestedTestAllTypes>(&arena);
  TestUtil::SetAllFields(original->mutable_payload());
  TestUtil::ExpectAllFieldsSet(original->payload());

  auto usage_original = arena.SpaceUsed();
  auto* moved = Arena::Create<NestedTestAllTypes>(&arena, std::move(*original));
  auto usage_by_move = arena.SpaceUsed() - usage_original;
  // The moved message fit in the initial block.
  ASSERT_GE(reinterpret_cast<char*>(moved), block.data());
  ASSERT_LT(reinterpret_cast<char*>(moved), block.data() + block.size());

  TestUtil::ExpectAllFieldsSet(moved->payload());

  // The only extra allocation with moves is sizeof(NestedTestAllTypes).
  // Align up to 8 bytes to match default arena alignment, as sizeof(T) may not
  // be a multiple of 8 on 32-bit platforms.
  EXPECT_EQ(usage_by_move, Align8(sizeof(NestedTestAllTypes)));
  EXPECT_LT(usage_by_move + Align8(sizeof(TestAllTypes)), usage_original);

  // Status after move is unspecified and must not be assumed. It's merely
  // checking current implementation specifics for protobuf internal.
  TestUtil::ExpectClear(original->payload());
}

TEST_F(ArenaTest, RepeatedFieldMoveCtorOnArena) {
  auto* original = Arena::Create<RepeatedField<int32_t>>(arena());
  original->Add(1);
  original->Add(2);
  ASSERT_EQ(original->size(), 2);
  ASSERT_EQ(original->Get(0), 1);
  ASSERT_EQ(original->Get(1), 2);

  auto* moved =
      Arena::Create<RepeatedField<int32_t>>(arena(), std::move(*original));

  EXPECT_EQ(moved->size(), 2);
  EXPECT_EQ(moved->Get(0), 1);
  EXPECT_EQ(moved->Get(1), 2);

  // Status after move is unspecified and must not be assumed. It's merely
  // checking current implementation specifics for protobuf internal.
  EXPECT_EQ(original->size(), 0);
}

TEST_F(ArenaTest, RepeatedPtrFieldMoveCtorOnArena) {
  ASSERT_EQ(arena()->SpaceUsed(), 0);

  auto* original = Arena::Create<RepeatedPtrField<TestAllTypes>>(arena());
  auto* msg = original->Add();
  TestUtil::SetAllFields(msg);
  TestUtil::ExpectAllFieldsSet(*msg);

  auto usage_original = arena()->SpaceUsed();
  auto* moved = Arena::Create<RepeatedPtrField<TestAllTypes>>(
      arena(), std::move(*original));
  auto usage_by_move = arena()->SpaceUsed() - usage_original;

  EXPECT_EQ(moved->size(), 1);
  TestUtil::ExpectAllFieldsSet(moved->Get(0));

  // The only extra allocation with moves is sizeof(RepeatedPtrField).
  // Align up to 8 bytes to match default arena alignment, as sizeof(T) may not
  // be a multiple of 8 on 32-bit platforms.
  EXPECT_EQ(usage_by_move,
            Align8(sizeof(internal::RepeatedPtrFieldWithArena<TestAllTypes>)));
  EXPECT_LT(usage_by_move + Align8(sizeof(TestAllTypes)), usage_original);

  // Status after move is unspecified and must not be assumed. It's merely
  // checking current implementation specifics for protobuf internal.
  EXPECT_EQ(original->size(), 0);
}

struct OnlyArenaConstructible {
  using InternalArenaConstructable_ = void;
  explicit OnlyArenaConstructible(Arena* arena) {}
};

TEST_F(ArenaTest, ArenaOnlyTypesCanBeConstructed) {
  (void)Arena::Create<OnlyArenaConstructible>(arena());
}

TEST_F(ArenaTest, GetConstructTypeWorks) {
  using T = TestAllTypes;
  using Peer = internal::ArenaTestPeer;
  using CT = typename Peer::ConstructType;
  EXPECT_EQ(CT::kDefault, (Peer::GetConstructType<T>()));
  EXPECT_EQ(CT::kCopy, (Peer::GetConstructType<T, const T&>()));
  EXPECT_EQ(CT::kCopy, (Peer::GetConstructType<T, T&>()));
  EXPECT_EQ(CT::kCopy, (Peer::GetConstructType<T, const T&&>()));
  EXPECT_EQ(CT::kMove, (Peer::GetConstructType<T, T&&>()));
  EXPECT_EQ(CT::kUnknown, (Peer::GetConstructType<T, double&>()));
  EXPECT_EQ(CT::kUnknown, (Peer::GetConstructType<T, T&, T&>()));

  // For non-protos, it's always unknown
  EXPECT_EQ(CT::kUnknown, (Peer::GetConstructType<int, const int&>()));
}

class DispatcherTestProto : public Message {
 public:
  using InternalArenaConstructable_ = void;
  using DestructorSkippable_ = void;
  // For the test below to construct.
  explicit constexpr DispatcherTestProto(std::in_place_t)
      : Message(static_cast<internal::ClassData*>(nullptr)) {}
  explicit DispatcherTestProto(internal::ArenaBundle arena_bundle)
      : Message(arena_bundle, nullptr) {
    ABSL_LOG(FATAL);
  }
  DispatcherTestProto(internal::ArenaBundle arena_bundle,
                      const DispatcherTestProto&)
      : Message(arena_bundle, nullptr) {
    ABSL_LOG(FATAL);
  }
  const internal::ClassData* GetClassData() const PROTOBUF_FINAL {
    ABSL_LOG(FATAL);
    return nullptr;
  }
};
DispatcherTestProto dispatcher_test_proto_instance(std::in_place);

// We use a specialization to inject behavior for the test.
// This test is very intrusive and will have to be fixed if we change the
// implementation of CreateMessage.
absl::string_view hook_called;
template <>
void* Arena::DefaultConstruct<DispatcherTestProto>(Arena*) {
  hook_called = "default";
  return &dispatcher_test_proto_instance;
}
template <>
void* Arena::CopyConstruct<DispatcherTestProto>(Arena*, const void*) {
  hook_called = "copy";
  return &dispatcher_test_proto_instance;
}
template <>
DispatcherTestProto* Arena::CreateArenaCompatible<DispatcherTestProto, int>(
    Arena*, int&&) {
  hook_called = "fallback";
  return &dispatcher_test_proto_instance;
}

TEST_F(ArenaTest, CreateArenaConstructable) {
  TestAllTypes original;
  TestUtil::SetAllFields(&original);

  auto copied = Arena::Create<TestAllTypes>(arena(), original);

  TestUtil::ExpectAllFieldsSet(*copied);
  EXPECT_EQ(copied->GetArena(), arena());
  EXPECT_EQ(copied->optional_nested_message().GetArena(), arena());
}

TEST_F(ArenaTest, CreateArenaCheckFailsOnTooLargeInput) {
  size_t max = std::numeric_limits<size_t>::max();

  EXPECT_DEATH(
      (void)Arena::CreateArray<double>(nullptr, max / sizeof(double) + 1),
      "Requested size is too large to fit into size_t");

  // For int32_t we trap even at this level because rounding up to 8 bytes will
  // overflow.
  EXPECT_DEATH(
      (void)Arena::CreateArray<int32_t>(nullptr, max / sizeof(int32_t)),
      "Requested size is too large to fit into size_t");
}

TEST_F(ArenaTest, CreateRepeatedPtrField) {
  auto repeated = Arena::Create<RepeatedPtrField<TestAllTypes>>(arena());
  TestUtil::SetAllFields(repeated->Add());

  TestUtil::ExpectAllFieldsSet(repeated->Get(0));
  EXPECT_EQ(repeated->GetArena(), arena());
  EXPECT_EQ(repeated->Get(0).GetArena(), arena());
  EXPECT_EQ(repeated->Get(0).optional_nested_message().GetArena(), arena());
}

TEST_F(ArenaTest, CreateMessageDispatchesToSpecialFunctions) {
  hook_called = "";
  (void)Arena::Create<DispatcherTestProto>(nullptr);
  EXPECT_EQ(hook_called, "default");

  DispatcherTestProto& ref = dispatcher_test_proto_instance;
  const DispatcherTestProto& cref = ref;

  hook_called = "";
  (void)Arena::Create<DispatcherTestProto>(nullptr);
  EXPECT_EQ(hook_called, "default");

  hook_called = "";
  (void)Arena::Create<DispatcherTestProto>(nullptr, ref);
  EXPECT_EQ(hook_called, "copy");

  hook_called = "";
  (void)Arena::Create<DispatcherTestProto>(nullptr, cref);
  EXPECT_EQ(hook_called, "copy");

  hook_called = "";
  (void)Arena::Create<DispatcherTestProto>(nullptr, 1);
  EXPECT_EQ(hook_called, "fallback");
}

TEST_F(ArenaTest, Parsing) {
  TestAllTypes original;
  TestUtil::SetAllFields(&original);

  // Test memory leak.
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  ABSL_CHECK(arena_message->ParseFromString(original.SerializeAsString()));
  TestUtil::ExpectAllFieldsSet(*arena_message);

  // Test that string fields have nul terminator bytes (earlier bug).
  EXPECT_EQ(strlen(original.optional_string().c_str()),
            strlen(arena_message->optional_string().c_str()));
}

TEST_F(ArenaTest, UnknownFields) {
  TestAllTypes original;
  TestUtil::SetAllFields(&original);

  // Test basic parsing into (populating) and reading out of unknown fields on
  // an arena()->
  TestEmptyMessage* arena_message = Arena::Create<TestEmptyMessage>(arena());
  ABSL_CHECK(arena_message->ParseFromString(original.SerializeAsString()));

  TestAllTypes copied;
  ABSL_CHECK(copied.ParseFromString(arena_message->SerializeAsString()));
  TestUtil::ExpectAllFieldsSet(copied);

  // Exercise UFS manual manipulation (setters).
  arena_message = Arena::Create<TestEmptyMessage>(arena());
  arena_message->mutable_unknown_fields()->AddVarint(
      TestAllTypes::kOptionalInt32FieldNumber, 42);
  copied.Clear();
  ABSL_CHECK(copied.ParseFromString(arena_message->SerializeAsString()));
  EXPECT_TRUE(copied.has_optional_int32());
  EXPECT_EQ(42, copied.optional_int32());

  // Exercise UFS swap path.
  TestEmptyMessage* arena_message_2 = Arena::Create<TestEmptyMessage>(arena());
  arena_message_2->Swap(arena_message);
  copied.Clear();
  ABSL_CHECK(copied.ParseFromString(arena_message_2->SerializeAsString()));
  EXPECT_TRUE(copied.has_optional_int32());
  EXPECT_EQ(42, copied.optional_int32());

  // Test field manipulation.
  TestEmptyMessage* arena_message_3 = Arena::Create<TestEmptyMessage>(arena());
  arena_message_3->mutable_unknown_fields()->AddVarint(1000, 42);
  arena_message_3->mutable_unknown_fields()->AddFixed32(1001, 42);
  arena_message_3->mutable_unknown_fields()->AddFixed64(1002, 42);
  arena_message_3->mutable_unknown_fields()->AddLengthDelimited(1003, "");
  arena_message_3->mutable_unknown_fields()->DeleteSubrange(0, 2);
  arena_message_3->mutable_unknown_fields()->DeleteByNumber(1002);
  arena_message_3->mutable_unknown_fields()->DeleteByNumber(1003);
  EXPECT_TRUE(arena_message_3->unknown_fields().empty());
}

TEST_F(ArenaTest, Swap) {
  Arena arena1;
  Arena arena2;
  TestAllTypes* arena1_message;
  TestAllTypes* arena2_message;

  // Case 1: Swap(), no UFS on either message, both messages on different
  // arenas. Arena pointers should remain the same after swap.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  arena2_message = Arena::Create<TestAllTypes>(&arena2);
  arena1_message->Swap(arena2_message);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(&arena2, arena2_message->GetArena());

  // Case 2: Swap(), UFS on one message, both messages on different arenas.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  arena2_message = Arena::Create<TestAllTypes>(&arena2);
  arena1_message->mutable_unknown_fields()->AddVarint(1, 42);
  arena1_message->Swap(arena2_message);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(&arena2, arena2_message->GetArena());
  EXPECT_EQ(0, arena1_message->unknown_fields().field_count());
  EXPECT_EQ(1, arena2_message->unknown_fields().field_count());
  EXPECT_EQ(42, arena2_message->unknown_fields().field(0).varint());

  // Case 3: Swap(), UFS on both messages, both messages on different arenas.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  arena2_message = Arena::Create<TestAllTypes>(&arena2);
  arena1_message->mutable_unknown_fields()->AddVarint(1, 42);
  arena2_message->mutable_unknown_fields()->AddVarint(2, 84);
  arena1_message->Swap(arena2_message);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(&arena2, arena2_message->GetArena());
  EXPECT_EQ(1, arena1_message->unknown_fields().field_count());
  EXPECT_EQ(1, arena2_message->unknown_fields().field_count());
  EXPECT_EQ(84, arena1_message->unknown_fields().field(0).varint());
  EXPECT_EQ(42, arena2_message->unknown_fields().field(0).varint());
}

TEST_F(ArenaTest, ReflectionSwapFields) {
  Arena arena1;
  Arena arena2;
  TestAllTypes* arena1_message;
  TestAllTypes* arena2_message;

  // Case 1: messages on different arenas, only one message is set.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  arena2_message = Arena::Create<TestAllTypes>(&arena2);
  TestUtil::SetAllFields(arena1_message);
  const Reflection* reflection = arena1_message->GetReflection();
  std::vector<const FieldDescriptor*> fields;
  reflection->ListFields(*arena1_message, &fields);
  reflection->SwapFields(arena1_message, arena2_message, fields);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(&arena2, arena2_message->GetArena());
  std::string output;
  ABSL_CHECK(arena1_message->SerializeToString(&output));
  EXPECT_EQ(0, output.size());
  TestUtil::ExpectAllFieldsSet(*arena2_message);
  reflection->SwapFields(arena1_message, arena2_message, fields);
  ABSL_CHECK(arena2_message->SerializeToString(&output));
  EXPECT_EQ(0, output.size());
  TestUtil::ExpectAllFieldsSet(*arena1_message);

  // Case 2: messages on different arenas, both messages are set.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  arena2_message = Arena::Create<TestAllTypes>(&arena2);
  TestUtil::SetAllFields(arena1_message);
  TestUtil::SetAllFields(arena2_message);
  reflection->SwapFields(arena1_message, arena2_message, fields);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(&arena2, arena2_message->GetArena());
  TestUtil::ExpectAllFieldsSet(*arena1_message);
  TestUtil::ExpectAllFieldsSet(*arena2_message);

  // Case 3: messages on different arenas with different lifetimes.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  {
    Arena arena3;
    TestAllTypes* arena3_message = Arena::Create<TestAllTypes>(&arena3);
    TestUtil::SetAllFields(arena3_message);
    reflection->SwapFields(arena1_message, arena3_message, fields);
  }
  TestUtil::ExpectAllFieldsSet(*arena1_message);

  // Case 4: one message on arena, the other on heap.
  arena1_message = Arena::Create<TestAllTypes>(&arena1);
  TestAllTypes message;
  TestUtil::SetAllFields(arena1_message);
  reflection->SwapFields(arena1_message, &message, fields);
  EXPECT_EQ(&arena1, arena1_message->GetArena());
  EXPECT_EQ(nullptr, message.GetArena());
  ABSL_CHECK(arena1_message->SerializeToString(&output));
  EXPECT_EQ(0, output.size());
  TestUtil::ExpectAllFieldsSet(message);
}

TEST_F(ArenaTest, SetAllocatedMessage) {
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  TestAllTypes::NestedMessage* nested = new TestAllTypes::NestedMessage;
  nested->set_bb(118);
  arena_message->set_allocated_optional_nested_message(nested);
  EXPECT_EQ(118, arena_message->optional_nested_message().bb());
}

TEST_F(ArenaTest, ReleaseMessage) {
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  arena_message->mutable_optional_nested_message()->set_bb(118);
  std::unique_ptr<TestAllTypes::NestedMessage> nested(
      arena_message->release_optional_nested_message());
  EXPECT_EQ(118, nested->bb());

  TestAllTypes::NestedMessage* released_null =
      arena_message->release_optional_nested_message();
  EXPECT_EQ(nullptr, released_null);
}

TEST_F(ArenaTest, SetAllocatedString) {
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  std::string* allocated_str = new std::string("hello");
  arena_message->set_allocated_optional_string(allocated_str);
  EXPECT_EQ("hello", arena_message->optional_string());
}

TEST_F(ArenaTest, ReleaseString) {
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  arena_message->set_optional_string("hello");
  std::unique_ptr<std::string> released_str(
      arena_message->release_optional_string());
  EXPECT_EQ("hello", *released_str);

  // Test default value.
}


TEST_F(ArenaTest, SwapBetweenArenasWithAllFieldsSet) {
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  {
    Arena arena2;
    TestAllTypes* arena2_message = Arena::Create<TestAllTypes>(&arena2);
    TestUtil::SetAllFields(arena2_message);
    arena2_message->Swap(arena1_message);
    std::string output;
    ABSL_CHECK(arena2_message->SerializeToString(&output));
    EXPECT_EQ(0, output.size());
  }
  TestUtil::ExpectAllFieldsSet(*arena1_message);
}

TEST_F(ArenaTest, SwapBetweenArenaAndNonArenaWithAllFieldsSet) {
  TestAllTypes non_arena_message;
  TestUtil::SetAllFields(&non_arena_message);
  {
    Arena arena2;
    TestAllTypes* arena2_message = Arena::Create<TestAllTypes>(&arena2);
    TestUtil::SetAllFields(arena2_message);
    arena2_message->Swap(&non_arena_message);
    TestUtil::ExpectAllFieldsSet(*arena2_message);
    TestUtil::ExpectAllFieldsSet(non_arena_message);
  }
}

TEST_F(ArenaTest, UnsafeArenaSwap) {
  Arena shared_arena;
  TestAllTypes* message1 = Arena::Create<TestAllTypes>(&shared_arena);
  TestAllTypes* message2 = Arena::Create<TestAllTypes>(&shared_arena);
  TestUtil::SetAllFields(message1);
  message1->UnsafeArenaSwap(message2);
  TestUtil::ExpectAllFieldsSet(*message2);
}

#if GTEST_HAS_DEATH_TEST
TEST_F(ArenaTest, InternalSwapScalarOnlyMessageChecksArenaMatch) {
  Arena arena1;
  Arena arena2;
  auto* message1 = Arena::Create<proto2_unittest::ForeignMessage>(&arena1);
  auto* message2 = Arena::Create<proto2_unittest::ForeignMessage>(&arena2);
  EXPECT_DEATH(
      internal::PrivateAccess::InternalSwapForTesting(*message1, *message2),
      HasSubstr("other->GetArena()"));
}
#endif  // GTEST_HAS_DEATH_TEST

TEST_F(ArenaTest, SwapBetweenArenasUsingReflection) {
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  {
    Arena arena2;
    TestAllTypes* arena2_message = Arena::Create<TestAllTypes>(&arena2);
    TestUtil::SetAllFields(arena2_message);
    const Reflection* r = arena2_message->GetReflection();
    r->Swap(arena1_message, arena2_message);
    std::string output;
    ABSL_CHECK(arena2_message->SerializeToString(&output));
    EXPECT_EQ(0, output.size());
  }
  TestUtil::ExpectAllFieldsSet(*arena1_message);
}

TEST_F(ArenaTest, SwapBetweenArenaAndNonArenaUsingReflection) {
  TestAllTypes non_arena_message;
  TestUtil::SetAllFields(&non_arena_message);
  {
    Arena arena2;
    TestAllTypes* arena2_message = Arena::Create<TestAllTypes>(&arena2);
    TestUtil::SetAllFields(arena2_message);
    const Reflection* r = arena2_message->GetReflection();
    r->Swap(&non_arena_message, arena2_message);
    TestUtil::ExpectAllFieldsSet(*arena2_message);
    TestUtil::ExpectAllFieldsSet(non_arena_message);
  }
}

TEST_F(ArenaTest, ReleaseFromArenaMessageMakesCopy) {
  TestAllTypes::NestedMessage* nested_msg = nullptr;
  std::string* nested_string = nullptr;
  {
    Arena arena;
    TestAllTypes* arena_message = Arena::Create<TestAllTypes>(&arena);
    arena_message->mutable_optional_nested_message()->set_bb(42);
    *arena_message->mutable_optional_string() = "Hello";
    nested_msg = arena_message->release_optional_nested_message();
    nested_string = arena_message->release_optional_string();
  }
  EXPECT_EQ(42, nested_msg->bb());
  EXPECT_EQ("Hello", *nested_string);
  delete nested_msg;
  delete nested_string;
}

#if PROTOBUF_RTTI
TEST_F(ArenaTest, ReleaseFromArenaMessageUsingReflectionMakesCopy) {
  TestAllTypes::NestedMessage* nested_msg = nullptr;
  // Note: no string: reflection API only supports releasing submessages.
  {
    Arena arena;
    TestAllTypes* arena_message = Arena::Create<TestAllTypes>(&arena);
    arena_message->mutable_optional_nested_message()->set_bb(42);
    const Reflection* r = arena_message->GetReflection();
    const FieldDescriptor* f = arena_message->GetDescriptor()->FindFieldByName(
        "optional_nested_message");
    nested_msg = DownCastMessage<TestAllTypes::NestedMessage>(
        r->ReleaseMessage(arena_message, f));
  }
  EXPECT_EQ(42, nested_msg->bb());
  delete nested_msg;
}
#endif  // PROTOBUF_RTTI

TEST_F(ArenaTest, SetAllocatedAcrossArenas) {
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  TestAllTypes::NestedMessage* heap_submessage =
      new TestAllTypes::NestedMessage();
  heap_submessage->set_bb(42);
  arena1_message->set_allocated_optional_nested_message(heap_submessage);
  // Should keep same object and add to arena's Own()-list.
  EXPECT_EQ(heap_submessage, arena1_message->mutable_optional_nested_message());
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
#if GTEST_HAS_DEATH_TEST
    EXPECT_DEBUG_DEATH(
        arena1_message->set_allocated_optional_nested_message(
            arena2_submessage),
        AnyOf(
            HasSubstr("submessage_arena"),
            HasSubstr("instance_arena == nullptr || instance_arena == arena")));
#endif
    EXPECT_NE(arena2_submessage,
              arena1_message->mutable_optional_nested_message());
  }

  TestAllTypes::NestedMessage* arena1_submessage =
      Arena::Create<TestAllTypes::NestedMessage>(&arena1);
  arena1_submessage->set_bb(42);
  TestAllTypes* heap_message = new TestAllTypes;
#if GTEST_HAS_DEATH_TEST
  EXPECT_DEBUG_DEATH(
      heap_message->set_allocated_optional_nested_message(arena1_submessage),
      AnyOf(HasSubstr("submessage_arena"),
            HasSubstr("instance_arena == nullptr || instance_arena == arena")));
#endif
  EXPECT_NE(arena1_submessage, heap_message->mutable_optional_nested_message());
  delete heap_message;
}

TEST_F(ArenaTest, UnsafeArenaSetAllocatedAcrossArenas) {
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    arena1_message->unsafe_arena_set_allocated_optional_nested_message(
        arena2_submessage);
    EXPECT_EQ(arena2_submessage,
              arena1_message->mutable_optional_nested_message());
    EXPECT_EQ(arena2_submessage,
              arena1_message->unsafe_arena_release_optional_nested_message());
  }

  TestAllTypes::NestedMessage* arena1_submessage =
      Arena::Create<TestAllTypes::NestedMessage>(&arena1);
  arena1_submessage->set_bb(42);
  TestAllTypes* heap_message = new TestAllTypes;
  heap_message->unsafe_arena_set_allocated_optional_nested_message(
      arena1_submessage);
  EXPECT_EQ(arena1_submessage, heap_message->mutable_optional_nested_message());
  EXPECT_EQ(arena1_submessage,
            heap_message->unsafe_arena_release_optional_nested_message());
  delete heap_message;
}

TEST_F(ArenaTest, SetAllocatedAcrossArenasWithReflection) {
  // Same as above, with reflection.
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  const Reflection* r = arena1_message->GetReflection();
  const Descriptor* d = arena1_message->GetDescriptor();
  const FieldDescriptor* msg_field =
      d->FindFieldByName("optional_nested_message");
  TestAllTypes::NestedMessage* heap_submessage =
      new TestAllTypes::NestedMessage();
  heap_submessage->set_bb(42);
  r->SetAllocatedMessage(arena1_message, heap_submessage, msg_field);
  // Should keep same object and add to arena's Own()-list.
  EXPECT_EQ(heap_submessage, arena1_message->mutable_optional_nested_message());
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
#if GTEST_HAS_DEATH_TEST
    EXPECT_DEBUG_DEATH(
        r->SetAllocatedMessage(arena1_message, arena2_submessage, msg_field),
        "GetArena");
#endif
    EXPECT_NE(arena2_submessage,
              arena1_message->mutable_optional_nested_message());
  }

  TestAllTypes::NestedMessage* arena1_submessage =
      Arena::Create<TestAllTypes::NestedMessage>(&arena1);
  arena1_submessage->set_bb(42);
  TestAllTypes* heap_message = new TestAllTypes;
#if GTEST_HAS_DEATH_TEST
  EXPECT_DEBUG_DEATH(
      r->SetAllocatedMessage(heap_message, arena1_submessage, msg_field),
      "GetArena");
#endif
  EXPECT_NE(arena1_submessage, heap_message->mutable_optional_nested_message());
  delete heap_message;
}

TEST_F(ArenaTest, UnsafeArenaSetAllocatedAcrossArenasWithReflection) {
  // Same as above, with reflection.
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  const Reflection* r = arena1_message->GetReflection();
  const Descriptor* d = arena1_message->GetDescriptor();
  const FieldDescriptor* msg_field =
      d->FindFieldByName("optional_nested_message");
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    r->UnsafeArenaSetAllocatedMessage(arena1_message, arena2_submessage,
                                      msg_field);
    EXPECT_EQ(arena2_submessage,
              arena1_message->mutable_optional_nested_message());
    EXPECT_EQ(arena2_submessage,
              arena1_message->unsafe_arena_release_optional_nested_message());
  }

  TestAllTypes::NestedMessage* arena1_submessage =
      Arena::Create<TestAllTypes::NestedMessage>(&arena1);
  arena1_submessage->set_bb(42);
  TestAllTypes* heap_message = new TestAllTypes;
  r->UnsafeArenaSetAllocatedMessage(heap_message, arena1_submessage, msg_field);
  EXPECT_EQ(arena1_submessage, heap_message->mutable_optional_nested_message());
  EXPECT_EQ(arena1_submessage,
            heap_message->unsafe_arena_release_optional_nested_message());
  delete heap_message;
}

TEST_F(ArenaTest, AddAllocatedWithReflection) {
  Arena arena1;
  ArenaMessage* arena1_message = Arena::Create<ArenaMessage>(&arena1);
  const Reflection* r = arena1_message->GetReflection();
  const Descriptor* d = arena1_message->GetDescriptor();
  // Message with cc_enable_arenas = true;
  const FieldDescriptor* fd = d->FindFieldByName("repeated_nested_message");
  r->AddMessage(arena1_message, fd);
  r->AddMessage(arena1_message, fd);
  r->AddMessage(arena1_message, fd);
  EXPECT_EQ(3, r->FieldSize(*arena1_message, fd));
}

TEST_F(ArenaTest, RepeatedPtrFieldAddClearedTest) {
  {
    RepeatedPtrField<TestAllTypes> repeated_field;
    EXPECT_TRUE(repeated_field.empty());
    EXPECT_EQ(0, repeated_field.size());
    // Ownership is passed to repeated_field.
    TestAllTypes* cleared = new TestAllTypes();
    repeated_field.AddAllocated(cleared);
    EXPECT_FALSE(repeated_field.empty());
    EXPECT_EQ(1, repeated_field.size());
  }
}

TEST_F(ArenaTest, AddAllocatedToRepeatedField) {
  // Heap->arena case.
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  for (int i = 0; i < 10; i++) {
    TestAllTypes::NestedMessage* heap_submessage =
        new TestAllTypes::NestedMessage();
    heap_submessage->set_bb(42);
    arena1_message->mutable_repeated_nested_message()->AddAllocated(
        heap_submessage);
    // Should not copy object -- will use arena_->Own().
    EXPECT_EQ(heap_submessage, &arena1_message->repeated_nested_message(i));
    EXPECT_EQ(42, arena1_message->repeated_nested_message(i).bb());
  }

  // Arena1->Arena2 case.
  arena1_message->Clear();
  for (int i = 0; i < 10; i++) {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    arena1_message->mutable_repeated_nested_message()->AddAllocated(
        arena2_submessage);
    ASSERT_THAT(arena1_message->repeated_nested_message(), testing::SizeIs(1));
    EXPECT_EQ(
        arena1_message->mutable_repeated_nested_message()->at(0).GetArena(),
        &arena1);
    arena1_message->clear_repeated_nested_message();
  }

  // Arena->heap case.
  TestAllTypes* heap_message = new TestAllTypes;
  for (int i = 0; i < 10; i++) {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    heap_message->mutable_repeated_nested_message()->AddAllocated(
        arena2_submessage);
    ASSERT_THAT(heap_message->repeated_nested_message(), testing::SizeIs(1));
    EXPECT_EQ(heap_message->mutable_repeated_nested_message()->at(0).GetArena(),
              nullptr);
    heap_message->clear_repeated_nested_message();
  }
  delete heap_message;

  // Heap->arena case for strings (which are not arena-allocated).
  arena1_message->Clear();
  for (int i = 0; i < 10; i++) {
    std::string* s = new std::string("Test");
    arena1_message->mutable_repeated_string()->AddAllocated(s);
    // Should not copy.
    EXPECT_EQ(s, &arena1_message->repeated_string(i));
    EXPECT_EQ("Test", arena1_message->repeated_string(i));
  }
}

TEST_F(ArenaTest, UnsafeArenaAddAllocatedToRepeatedField) {
  // Heap->arena case.
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  {
    auto* heap_submessage = new TestAllTypes::NestedMessage;
    arena1_message->mutable_repeated_nested_message()->UnsafeArenaAddAllocated(
        heap_submessage);
    // Should not copy object.
    EXPECT_EQ(heap_submessage, &arena1_message->repeated_nested_message(0));
    EXPECT_EQ(heap_submessage, arena1_message->mutable_repeated_nested_message()
                                   ->UnsafeArenaReleaseLast());
    delete heap_submessage;
  }

  // Arena1->Arena2 case.
  arena1_message->Clear();
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    arena1_message->mutable_repeated_nested_message()->UnsafeArenaAddAllocated(
        arena2_submessage);
    // Should own object.
    EXPECT_EQ(arena2_submessage, &arena1_message->repeated_nested_message(0));
    EXPECT_EQ(arena2_submessage,
              arena1_message->mutable_repeated_nested_message()
                  ->UnsafeArenaReleaseLast());
  }

  // Arena->heap case.
  TestAllTypes* heap_message = new TestAllTypes;
  {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    heap_message->mutable_repeated_nested_message()->UnsafeArenaAddAllocated(
        arena2_submessage);
    // Should own object.
    EXPECT_EQ(arena2_submessage, &heap_message->repeated_nested_message(0));
    EXPECT_EQ(arena2_submessage, heap_message->mutable_repeated_nested_message()
                                     ->UnsafeArenaReleaseLast());
  }
  delete heap_message;

  // Heap->arena case for strings (which are not arena-allocated).
  arena1_message->Clear();
  {
    std::string* s = new std::string("Test");
    arena1_message->mutable_repeated_string()->UnsafeArenaAddAllocated(s);
    // Should not copy.
    EXPECT_EQ(s, &arena1_message->repeated_string(0));
    EXPECT_EQ("Test", arena1_message->repeated_string(0));
    delete arena1_message->mutable_repeated_string()->UnsafeArenaReleaseLast();
  }
}

TEST_F(ArenaTest, AddAllocatedToRepeatedFieldViaReflection) {
  // Heap->arena case.
  Arena arena1;
  TestAllTypes* arena1_message = Arena::Create<TestAllTypes>(&arena1);
  const Reflection* r = arena1_message->GetReflection();
  const Descriptor* d = arena1_message->GetDescriptor();
  const FieldDescriptor* fd = d->FindFieldByName("repeated_nested_message");
  for (int i = 0; i < 10; i++) {
    TestAllTypes::NestedMessage* heap_submessage =
        new TestAllTypes::NestedMessage;
    heap_submessage->set_bb(42);
    r->AddAllocatedMessage(arena1_message, fd, heap_submessage);
    // Should not copy object -- will use arena_->Own().
    EXPECT_EQ(heap_submessage, &arena1_message->repeated_nested_message(i));
    EXPECT_EQ(42, arena1_message->repeated_nested_message(i).bb());
  }

  // Arena1->Arena2 case.
  arena1_message->Clear();
  for (int i = 0; i < 10; i++) {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    r->AddAllocatedMessage(arena1_message, fd, arena2_submessage);
    ASSERT_THAT(arena1_message->repeated_nested_message(), testing::SizeIs(1));
    EXPECT_EQ(
        arena1_message->mutable_repeated_nested_message()->at(0).GetArena(),
        &arena1);
    arena1_message->clear_repeated_nested_message();
  }

  // Arena->heap case.
  TestAllTypes* heap_message = new TestAllTypes;
  for (int i = 0; i < 10; i++) {
    Arena arena2;
    TestAllTypes::NestedMessage* arena2_submessage =
        Arena::Create<TestAllTypes::NestedMessage>(&arena2);
    arena2_submessage->set_bb(42);
    r->AddAllocatedMessage(heap_message, fd, arena2_submessage);
    ASSERT_THAT(heap_message->repeated_nested_message(), testing::SizeIs(1));
    EXPECT_EQ(heap_message->mutable_repeated_nested_message()->at(0).GetArena(),
              nullptr);
    heap_message->clear_repeated_nested_message();
  }
  delete heap_message;
}

TEST_F(ArenaTest, ReleaseLastRepeatedField) {
  // Release from arena-allocated repeated field and ensure that returned object
  // is heap-allocated.
  TestAllTypes* arena_message = Arena::Create<TestAllTypes>(arena());
  for (int i = 0; i < 10; i++) {
    TestAllTypes::NestedMessage* nested =
        Arena::Create<TestAllTypes::NestedMessage>(arena());
    nested->set_bb(42);
    arena_message->mutable_repeated_nested_message()->AddAllocated(nested);
  }

  for (int i = 0; i < 10; i++) {
    const TestAllTypes::NestedMessage* orig_submessage =
        &arena_message->repeated_nested_message(10 - 1 - i);  // last element
    TestAllTypes::NestedMessage* released =
        arena_message->mutable_repeated_nested_message()->ReleaseLast();
    EXPECT_NE(released, orig_submessage);
    EXPECT_EQ(42, released->bb());
    delete released;
  }

  // Test UnsafeArenaReleaseLast().
  for (int i = 0; i < 10; i++) {
    TestAllTypes::NestedMessage* nested =
        Arena::Create<TestAllTypes::NestedMessage>(arena());
    nested->set_bb(42);
    arena_message->mutable_repeated_nested_message()->AddAllocated(nested);
  }

  for (int i = 0; i < 10; i++) {
    const TestAllTypes::NestedMessage* orig_submessage =
        &arena_message->repeated_nested_message(10 - 1 - i);  // last element
    TestAllTypes::NestedMessage* released =
        arena_message->mutable_repeated_nested_message()
            ->UnsafeArenaReleaseLast();
    EXPECT_EQ(released, orig_submessage);
    EXPECT_EQ(42, released->bb());
    // no delete -- |released| is on the arena()->
  }

  // Test string case as well. ReleaseLast() in this case must copy the
  // string, even though it was originally heap-allocated and its pointer
  // was simply appended to the repeated field's internal vector, because the
  // string was placed on the arena's destructor list and cannot be removed
  // from that list (so the arena permanently owns the original instance).
  arena_message->Clear();
  for (int i = 0; i < 10; i++) {
    std::string* s = new std::string("Test");
    arena_message->mutable_repeated_string()->AddAllocated(s);
  }
  for (int i = 0; i < 10; i++) {
    const std::string* orig_element =
        &arena_message->repeated_string(10 - 1 - i);
    std::string* released =
        arena_message->mutable_repeated_string()->ReleaseLast();
    EXPECT_NE(released, orig_element);
    EXPECT_EQ("Test", *released);
    delete released;
  }
}

TEST_F(ArenaTest, UnsafeArenaAddAllocated) {
  TestAllTypes* message = Arena::Create<TestAllTypes>(arena());
  for (int i = 0; i < 10; i++) {
    std::string* arena_string = Arena::Create<std::string>(arena());
    message->mutable_repeated_string()->UnsafeArenaAddAllocated(arena_string);
    EXPECT_EQ(arena_string, message->mutable_repeated_string(i));
  }
}

TEST_F(ArenaTest, OneofMerge) {
  TestAllTypes* message0 = Arena::Create<TestAllTypes>(arena());
  TestAllTypes* message1 = Arena::Create<TestAllTypes>(arena());

  message0->set_oneof_string("x");
  ASSERT_TRUE(message0->has_oneof_string());
  message1->set_oneof_string("y");
  ASSERT_TRUE(message1->has_oneof_string());
  EXPECT_EQ("x", message0->oneof_string());
  EXPECT_EQ("y", message1->oneof_string());
  message0->MergeFrom(*message1);
  EXPECT_EQ("y", message0->oneof_string());
  EXPECT_EQ("y", message1->oneof_string());
}

TEST_F(ArenaTest, ArenaOneofReflection) {
  TestAllTypes* message = Arena::Create<TestAllTypes>(arena());
  const Descriptor* desc = message->GetDescriptor();
  const Reflection* refl = message->GetReflection();

  const FieldDescriptor* string_field = desc->FindFieldByName("oneof_string");
  const FieldDescriptor* msg_field =
      desc->FindFieldByName("oneof_nested_message");
  const OneofDescriptor* oneof = desc->FindOneofByName("oneof_field");

  refl->SetString(message, string_field, "Test value");
  EXPECT_TRUE(refl->HasOneof(*message, oneof));
  refl->ClearOneof(message, oneof);
  EXPECT_FALSE(refl->HasOneof(*message, oneof));

  Message* submsg = refl->MutableMessage(message, msg_field);
  EXPECT_TRUE(refl->HasOneof(*message, oneof));
  refl->ClearOneof(message, oneof);
  EXPECT_FALSE(refl->HasOneof(*message, oneof));
  refl->MutableMessage(message, msg_field);
  EXPECT_TRUE(refl->HasOneof(*message, oneof));
  submsg = refl->ReleaseMessage(message, msg_field);
  EXPECT_FALSE(refl->HasOneof(*message, oneof));
  EXPECT_FALSE(internal::HasArena(*submsg));
  delete submsg;
}

void TestSwapRepeatedField(Arena* arena1, Arena* arena2) {
  // Test "safe" (copying) semantics for direct Swap() on RepeatedPtrField
  // between arenas.
  auto* field1 = Arena::Create<RepeatedPtrField<TestAllTypes>>(arena1);
  auto* field2 = Arena::Create<RepeatedPtrField<TestAllTypes>>(arena2);
  for (int i = 0; i < 10; i++) {
    TestAllTypes* t = Arena::Create<TestAllTypes>(arena1);
    t->set_optional_string("field1");
    t->set_optional_int32(i);
    if (arena1 != nullptr) {
      field1->UnsafeArenaAddAllocated(t);
    } else {
      field1->AddAllocated(t);
    }
  }
  for (int i = 0; i < 5; i++) {
    TestAllTypes* t = Arena::Create<TestAllTypes>(arena2);
    t->set_optional_string("field2");
    t->set_optional_int32(i);
    if (arena2 != nullptr) {
      field2->UnsafeArenaAddAllocated(t);
    } else {
      field2->AddAllocated(t);
    }
  }
  field1->Swap(field2);
  EXPECT_EQ(5, field1->size());
  EXPECT_EQ(10, field2->size());
  EXPECT_TRUE(std::string("field1") == field2->Get(0).optional_string());
  EXPECT_TRUE(std::string("field2") == field1->Get(0).optional_string());
  // Ensure that fields retained their original order:
  for (int i = 0; i < field1->size(); i++) {
    EXPECT_EQ(i, field1->Get(i).optional_int32());
  }
  for (int i = 0; i < field2->size(); i++) {
    EXPECT_EQ(i, field2->Get(i).optional_int32());
  }

  if (arena1 == nullptr) {
    delete field1;
  }
  if (arena2 == nullptr) {
    delete field2;
  }
}

TEST_F(ArenaTest, SwapRepeatedField) {
  TestSwapRepeatedField(arena(), arena());
}

TEST_F(ArenaTest, SwapRepeatedFieldWithDifferentArenas) {
  Arena arena1;
  Arena arena2;
  TestSwapRepeatedField(&arena1, &arena2);
}

TEST_F(ArenaTest, SwapRepeatedFieldWithNoArenaOnRightHandSide) {
  TestSwapRepeatedField(arena(), nullptr);
}

TEST_F(ArenaTest, SwapRepeatedFieldWithNoArenaOnLeftHandSide) {
  TestSwapRepeatedField(nullptr, arena());
}

TEST_F(ArenaTest, ExtensionsOnArena) {
  // Ensure no leaks.
  TestAllExtensions* message_ext = Arena::Create<TestAllExtensions>(arena());
  message_ext->SetExtension(proto2_unittest::optional_int32_extension, 42);
  message_ext->SetExtension(proto2_unittest::optional_string_extension,
                            std::string("test"));
  message_ext
      ->MutableExtension(proto2_unittest::optional_nested_message_extension)
      ->set_bb(42);
}

TEST_F(ArenaTest, RepeatedFieldOnArena) {
  // Preallocate an initial arena block to avoid mallocs during hooked region.
  std::vector<char> arena_block(1024 * 1024);
  Arena arena(arena_block.data(), arena_block.size());
  const size_t initial_allocated_size = arena.SpaceAllocated();

  {
    // Fill some repeated fields on the arena to test for leaks. Also that the
    // newly allocated memory is approximately the size of the cleanups for the
    // repeated messages.
    auto* repeated_int32 = Arena::Create<RepeatedField<int32_t>>(&arena);
    auto* repeated_message =
        Arena::Create<RepeatedPtrField<TestAllTypes>>(&arena);
    for (int i = 0; i < 100; i++) {
      repeated_int32->Add(42);
      repeated_message->Add()->set_optional_int32(42);
      EXPECT_EQ(&arena, repeated_message->Get(0).GetArena());
      const TestAllTypes* msg_in_repeated_field = &repeated_message->Get(0);
      TestAllTypes* msg = repeated_message->UnsafeArenaReleaseLast();
      EXPECT_EQ(msg_in_repeated_field, msg);
    }

    // UnsafeArenaExtractSubrange (i) should not leak and (ii) should return
    // on-arena pointers.
    for (int i = 0; i < 10; i++) {
      repeated_message->Add()->set_optional_int32(42);
    }
    TestAllTypes* extracted_messages[5];
    repeated_message->UnsafeArenaExtractSubrange(0, 5, extracted_messages);
    EXPECT_EQ(&arena, repeated_message->Get(0).GetArena());
    EXPECT_EQ(5, repeated_message->size());
    // Upper bound of the size of the cleanups of new repeated messages.
    const size_t upperbound_cleanup_size =
        2 * 110 * sizeof(internal::cleanup::CleanupNode);
    EXPECT_GT(initial_allocated_size + upperbound_cleanup_size,
              arena.SpaceAllocated());
  }

  // Now test ExtractSubrange's copying semantics.
  {
    auto* repeated_message =
        Arena::Create<RepeatedPtrField<TestAllTypes>>(&arena);
    for (int i = 0; i < 100; i++) {
      repeated_message->Add()->set_optional_int32(42);
    }

    TestAllTypes* extracted_messages[5];
    // ExtractSubrange should copy to the heap.
    repeated_message->ExtractSubrange(0, 5, extracted_messages);
    EXPECT_EQ(nullptr, extracted_messages[0]->GetArena());
    // We need to free the heap-allocated messages to prevent a leak.
    for (int i = 0; i < 5; i++) {
      delete extracted_messages[i];
      extracted_messages[i] = nullptr;
    }
  }

  // Now check that we can create RepeatedFields/RepeatedPtrFields themselves on
  // the arena. They have the necessary type traits so that they can behave like
  // messages in this way. This is useful for higher-level generic templated
  // code that may allocate messages or repeated fields of messages on an arena.
  {
    RepeatedPtrField<TestAllTypes>* repeated_ptr_on_arena =
        Arena::Create<RepeatedPtrField<TestAllTypes>>(&arena);
    for (int i = 0; i < 10; i++) {
      // Add some elements and let the leak-checker ensure that everything is
      // freed.
      repeated_ptr_on_arena->Add();
    }

    RepeatedField<int>* repeated_int_on_arena =
        Arena::Create<RepeatedField<int>>(&arena);
    for (int i = 0; i < 100; i++) {
      repeated_int_on_arena->Add(i);
    }

  }

  arena.Reset();
}


#if PROTOBUF_RTTI
TEST_F(ArenaTest, MutableMessageReflection) {
  TestAllTypes* message = Arena::Create<TestAllTypes>(arena());
  const Reflection* r = message->GetReflection();
  const Descriptor* d = message->GetDescriptor();
  const FieldDescriptor* field = d->FindFieldByName("optional_nested_message");
  TestAllTypes::NestedMessage* submessage =
      DownCastMessage<TestAllTypes::NestedMessage>(
          r->MutableMessage(message, field));
  TestAllTypes::NestedMessage* submessage_expected =
      message->mutable_optional_nested_message();

  EXPECT_EQ(submessage_expected, submessage);
  EXPECT_EQ(arena(), submessage->GetArena());

  const FieldDescriptor* oneof_field =
      d->FindFieldByName("oneof_nested_message");
  submessage = DownCastMessage<TestAllTypes::NestedMessage>(
      r->MutableMessage(message, oneof_field));
  submessage_expected = message->mutable_oneof_nested_message();

  EXPECT_EQ(submessage_expected, submessage);
  EXPECT_EQ(arena(), submessage->GetArena());
}
#endif  // PROTOBUF_RTTI


TEST_F(ArenaTest, ClearOneofMessageOnArena) {
  if (!internal::DebugHardenClearOneofMessageOnArena()) {
    GTEST_SKIP() << "arena allocated oneof message fields are not hardened.";
  }
  if (google::protobuf::internal::ForceEagerlyVerifiedLazyInProtoc()) {
    GTEST_SKIP() << "Forced layout invalidates the test.";
  }

  auto* message = Arena::Create<unittest::TestOneof2>(arena());
  // Intentionally nested to force poisoning recursively to catch the access.
  auto* child =
      message->mutable_foo_message()->mutable_child()->mutable_child();
  child->set_moo_int(100);
  message->clear_foo_message();

  if (internal::HasMemoryPoisoning()) {
#if GTEST_HAS_DEATH_TEST
    EXPECT_DEATH(EXPECT_EQ(child->moo_int(), 0), "use-after-poison");
#endif  // !GTEST_HAS_DEATH_TEST
  } else {
    EXPECT_NE(child->moo_int(), 100);
  }
}

TEST_F(ArenaTest, CopyValuesWithinOneof) {
  if (!internal::DebugHardenClearOneofMessageOnArena()) {
    GTEST_SKIP() << "arena allocated oneof message fields are not hardened.";
  }

  auto* message = Arena::Create<unittest::TestOneof>(arena());
  auto* foo = message->mutable_foogroup();
  foo->set_a(100);
  foo->set_b("hello world");
  if (internal::ForceInlineStringInProtoc() && internal::HasMemoryPoisoning()) {
#if GTEST_HAS_DEATH_TEST
    EXPECT_DEATH(message->set_foo_string(message->foogroup().b()),
                 "use-after-poison");
#endif  // !GTEST_HAS_DEATH_TEST
    return;
  } else {
    message->set_foo_string(message->foogroup().b());
  }

  // As a debug hardening measure, `set_foo_string` would clear `foo` in
  // (!NDEBUG && !ASAN) and the copy wouldn't work.
  EXPECT_TRUE(message->foo_string().empty()) << message->foo_string();
}

void FillArenaAwareFields(TestAllTypes* message) {
  std::string test_string = "hello world";
  message->set_optional_int32(42);
  message->set_optional_string(test_string);
  message->set_optional_bytes(test_string);
  message->mutable_optional_nested_message()->set_bb(42);

  message->set_oneof_uint32(42);
  message->mutable_oneof_nested_message()->set_bb(42);
  message->set_oneof_string(test_string);
  message->set_oneof_bytes(test_string);

  message->add_repeated_int32(42);
  // No repeated string: not yet arena-aware.
  message->add_repeated_nested_message()->set_bb(42);
  message->mutable_optional_lazy_message()->set_bb(42);
}

// Test: no allocations occur on heap while touching all supported field types.
TEST_F(ArenaTest, NoHeapAllocationsTest) {
  if (internal::DebugHardenClearOneofMessageOnArena()) {
    GTEST_SKIP() << "debug hardening may cause heap allocation.";
  }

  // Allocate a large initial block to avoid mallocs during hooked test.
  std::vector<char> arena_block(128 * 1024);
  ArenaOptions options;
  options.initial_block = &arena_block[0];
  options.initial_block_size = arena_block.size();
  Arena arena(options);

  {
    // We need to call Arena::Create before NoHeapChecker because the ArenaDtor
    // allocates a new cleanup chunk.
    TestAllTypes* message = Arena::Create<TestAllTypes>(&arena);


    FillArenaAwareFields(message);
  }

  arena.Reset();
}

#if PROTOBUF_RTTI
// Test construction on an arena via generic MessageLite interface. We should be
// able to successfully deserialize on the arena without incurring heap
// allocations, i.e., everything should still be arena-allocation-aware.
TEST_F(ArenaTest, MessageLiteOnArena) {
  std::vector<char> arena_block(128 * 1024);
  ArenaOptions options;
  options.initial_block = &arena_block[0];
  options.initial_block_size = arena_block.size();
  Arena arena(options);
  const MessageLite* prototype = &TestAllTypes::default_instance();

  TestAllTypes initial_message;
  FillArenaAwareFields(&initial_message);
  std::string serialized;
  ABSL_CHECK(initial_message.SerializeToString(&serialized));

  {
    MessageLite* generic_message = prototype->New(&arena);


    EXPECT_TRUE(generic_message != nullptr);
    EXPECT_EQ(&arena, generic_message->GetArena());
    EXPECT_TRUE(generic_message->ParseFromString(serialized));
    TestAllTypes* deserialized = static_cast<TestAllTypes*>(generic_message);
    EXPECT_EQ(42, deserialized->optional_int32());
  }

  arena.Reset();
}
#endif  // PROTOBUF_RTTI

TEST_F(ArenaTest, SpaceAllocated_and_Used) {
  Arena arena_1;
  EXPECT_EQ(0, arena_1.SpaceAllocated());
  EXPECT_EQ(0, arena_1.SpaceUsed());
  EXPECT_EQ(0, arena_1.Reset());
  EXPECT_NE(Arena::CreateArray<char>(&arena_1, 320), nullptr);
  // Arena will allocate slightly more than 320 for the block headers.
  EXPECT_LE(320, arena_1.SpaceAllocated());
  EXPECT_EQ(Align8(320), arena_1.SpaceUsed());
  EXPECT_LE(320, arena_1.Reset());

  // Test with initial block.
  std::vector<char> arena_block(1024);
  ArenaOptions options;
  options.start_block_size = 256;
  options.max_block_size = 8192;
  options.initial_block = &arena_block[0];
  options.initial_block_size = arena_block.size();
  Arena arena_2(options);
  EXPECT_EQ(1024, arena_2.SpaceAllocated());
  EXPECT_EQ(0, arena_2.SpaceUsed());
  EXPECT_EQ(1024, arena_2.Reset());
  EXPECT_NE(Arena::CreateArray<char>(&arena_2, 55), nullptr);
  EXPECT_EQ(1024, arena_2.SpaceAllocated());
  EXPECT_EQ(Align8(55), arena_2.SpaceUsed());
  EXPECT_EQ(1024, arena_2.Reset());
}

namespace {

void VerifyArenaOverhead(Arena& arena, size_t overhead) {
  EXPECT_EQ(0, arena.SpaceAllocated());

  // Allocate a tiny block and record the allocation size.
  constexpr size_t kTinySize = 8;
  EXPECT_NE(Arena::CreateArray<char>(&arena, kTinySize), nullptr);
  uint64_t space_allocated = arena.SpaceAllocated();

  // Next allocation expects to fill up the block but no new block.
  uint64_t next_size = space_allocated - overhead - kTinySize;
  EXPECT_NE(Arena::CreateArray<char>(&arena, next_size), nullptr);

  EXPECT_EQ(space_allocated, arena.SpaceAllocated());
}

}  // namespace

TEST_F(ArenaTest, FirstArenaOverhead) {
  Arena arena;
  VerifyArenaOverhead(arena, internal::SerialArena::kBlockHeaderSize +
                                 internal::ArenaSeedPolicy::kArenaPtrSize);
}

#if defined(PROTOBUF_SMALLER_MESSAGE_LITE)
TEST(EncodedArenaAlignmentTest, AddressAlignment) {
  using internal::EncodedArenaAlignment;
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(0x1), uint32_t{0x1});
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(0x1008), uint32_t{0x8});
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(0x1100), uint32_t{0x100});
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(0x40000000),
            uint32_t{0x40000000});

  // Alignments of `kMaxAlignment` and above are capped at `kMaxAlignment`.
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(
                EncodedArenaAlignment::kMaxAlignment),
            EncodedArenaAlignment::kMaxAlignment);
  EXPECT_EQ(EncodedArenaAlignment::AddressAlignment(
                2 * EncodedArenaAlignment::kMaxAlignment),
            EncodedArenaAlignment::kMaxAlignment);
}
#endif  // PROTOBUF_SMALLER_MESSAGE_LITE

static_assert(internal::ArenaSeedPolicy::kEnableArenaSeeding ==
                  !std::is_empty_v<internal::EncodedArenaAlignment>,
              "internal::EncodedArenaAlignment should be an empty class when "
              "Arena seeding is disabled.");

namespace {

constexpr size_t kMinArenaSeedAlignment =
    internal::ArenaSeedPolicy::kMinArenaSeedAlignmentValue;

// Returns whether `block` starts with an arena seed pointing to `arena`. If the
// block is not seeded, it starts with an `ArenaBlock` header, whose first
// member (`next`) can never point to `arena`.
bool IsSeededWith(const void* block, const Arena& arena) {
  const void* seed;
  std::memcpy(&seed, block, sizeof(seed));
  return seed == &arena;
}

// Returns the arena found from the message `value_offset` bytes into the
// allocation `res`.
Arena* FindArena(const internal::MessageAllocationResult& res,
                 size_t value_offset = 0) {
  return res.encoded_arena_alignment.FindArena(static_cast<char*>(res.ptr) +
                                               value_offset);
}

}  // namespace

namespace {

// The offsets, from a `kMinArenaSeedAlignment`-aligned address, of the arena
// blocks in the seeding tests: either aligned for an arena seed, or only
// aligned for an arena block.
constexpr size_t kAlignedOffset = 0;
constexpr size_t kUnderalignedOffset = internal::ArenaAlignDefault::kAlign;

// Tests an arena with a user-provided initial block, either freshly created or
// after a `Reset()`.
class ArenaSeedInitialBlockTest : public testing::Test {
 protected:
  static constexpr size_t kBlockSize = 1024;

  void SetUp() override {
    if (reset_) {
      EXPECT_NE(Arena::CreateArray<char>(&arena_, 8), nullptr);
      EXPECT_EQ(arena_.Reset(), kBlockSize);
    }
  }

  bool ExpectSeeded() const {
    return internal::ArenaSeedPolicy::kEnableArenaSeeding &&
           offset_ == kAlignedOffset;
  }

  internal::MessageAllocationResult AllocateMessage(size_t allocation_size) {
    return internal::ArenaTestPeer::AllocateMessage(arena_, allocation_size);
  }

  const size_t offset_ = PB_TEST_CHOOSE_VALUE(
      (kAlignedOffset, kUnderalignedOffset), {"aligned", "underaligned"});
  const bool reset_ =
      PB_TEST_CHOOSE_VALUE((false, true), {"initial", "after_reset"});
  alignas(
      kMinArenaSeedAlignment) char storage_[kUnderalignedOffset + kBlockSize];
  char* const block_ = storage_ + offset_;
  Arena arena_{block_, kBlockSize};
};

}  // namespace

PB_TEST_F(ArenaSeedInitialBlockTest, SeedsOnlyAlignedBlock) {
  EXPECT_EQ(IsSeededWith(block_, arena_), ExpectSeeded());
}

PB_TEST_F(ArenaSeedInitialBlockTest, FirstAllocationFollowsSeedAndHeader) {
  const size_t seed_size =
      ExpectSeeded() ? internal::ArenaSeedPolicy::kArenaPtrSize : 0;
  EXPECT_EQ(Arena::CreateArray<char>(&arena_, 8),
            block_ + seed_size + internal::SerialArena::kBlockHeaderSize);
}

PB_TEST_F(ArenaSeedInitialBlockTest, SpaceAllocatedIncludesSeed) {
  EXPECT_EQ(arena_.SpaceAllocated(), kBlockSize);
}

PB_TEST_F(ArenaSeedInitialBlockTest, MessageFindsArena) {
  if (!internal::ArenaSeedPolicy::kEnableArenaSeeding) {
    GTEST_SKIP() << "Requires arena seeding.";
  }
  EXPECT_EQ(FindArena(AllocateMessage(/*allocation_size=*/64)), &arena_);
}

PB_TEST_F(ArenaSeedInitialBlockTest, MessageArenaAlignment) {
  if (!internal::ArenaSeedPolicy::kEnableArenaSeeding) {
    GTEST_SKIP() << "Requires arena seeding.";
  }
  const auto res = AllocateMessage(/*allocation_size=*/64);
  if (ExpectSeeded()) {
    // The message is covered by the seed at the start of the block.
    EXPECT_EQ(res.encoded_arena_alignment.alignment(),
              internal::EncodedArenaAlignment::AddressAlignment(
                  reinterpret_cast<uintptr_t>(block_)));
  } else {
    // The block has no seed, so the message gets a seed directly before it.
    EXPECT_EQ(res.encoded_arena_alignment.alignment(),
              internal::ArenaAlignDefault::kAlign);
    EXPECT_TRUE(IsSeededWith(
        static_cast<char*>(res.ptr) - internal::ArenaSeedPolicy::kArenaPtrSize,
        arena_));
  }
}

namespace {

// Arena block allocation hooks that return blocks offset by `offset` bytes from
// a `kMinArenaSeedAlignment`-aligned address, and that record the size of every
// live block in `*live_blocks`.
struct SeedTestBlockAllocator {
  static constexpr std::align_val_t kAlign{kMinArenaSeedAlignment};

  static inline size_t offset = 0;
  static inline std::vector<std::pair<void*, size_t>>* live_blocks = nullptr;

  static void* Alloc(size_t n) {
    void* p = static_cast<char*>(::operator new(offset + n, kAlign)) + offset;
    live_blocks->emplace_back(p, n);
    return p;
  }

  static void Dealloc(void* p, size_t n) {
    auto it = std::find_if(live_blocks->begin(), live_blocks->end(),
                           [p](const auto& block) { return block.first == p; });
    ASSERT_NE(it, live_blocks->end()) << "freed unknown block " << p;
    // The arena must free the whole block, including any seed, with the size
    // it was allocated with.
    EXPECT_EQ(it->second, n) << "block " << p;
    live_blocks->erase(it);
    ::operator delete(static_cast<char*>(p) - offset, kAlign);
  }
};

// Tests an arena with several blocks from `SeedTestBlockAllocator`, either
// freshly allocated or after a `Reset()`.
class ArenaSeedBlockAllocTest : public testing::Test {
 protected:
  void SetUp() override {
    // Allocate enough to need several blocks.
    for (int i = 0; i < 8; ++i) {
      EXPECT_NE(Arena::CreateArray<char>(&*arena_, 4096), nullptr);
    }
    ASSERT_GT(live_blocks_.size(), 1);
    if (reset_) arena_->Reset();
  }

  ~ArenaSeedBlockAllocTest() override {
    arena_.reset();
    SeedTestBlockAllocator::live_blocks = nullptr;
  }

  bool ExpectSeeded() const {
    return internal::ArenaSeedPolicy::kEnableArenaSeeding &&
           offset_ == kAlignedOffset;
  }

  const size_t offset_ = PB_TEST_CHOOSE_VALUE(
      (kAlignedOffset, kUnderalignedOffset), {"aligned", "underaligned"});
  const bool reset_ =
      PB_TEST_CHOOSE_VALUE((false, true), {"initial", "after_reset"});
  std::vector<std::pair<void*, size_t>> live_blocks_;
  const ArenaOptions options_ = InstallAllocator();
  std::optional<Arena> arena_{std::in_place, options_};

 private:
  ArenaOptions InstallAllocator() {
    SeedTestBlockAllocator::offset = offset_;
    SeedTestBlockAllocator::live_blocks = &live_blocks_;
    ArenaOptions options;
    options.block_alloc = &SeedTestBlockAllocator::Alloc;
    options.block_dealloc = &SeedTestBlockAllocator::Dealloc;
    return options;
  }
};

}  // namespace

PB_TEST_F(ArenaSeedBlockAllocTest, SeedsOnlyAlignedBlocks) {
  for (const auto& [block, size] : live_blocks_) {
    EXPECT_EQ(IsSeededWith(block, *arena_), ExpectSeeded())
        << "block " << block;
  }
}

PB_TEST_F(ArenaSeedBlockAllocTest, SpaceAllocatedIncludesSeeds) {
  uint64_t total_size = 0;
  for (const auto& [block, size] : live_blocks_) total_size += size;
  EXPECT_EQ(arena_->SpaceAllocated(), total_size);
}

PB_TEST_F(ArenaSeedBlockAllocTest, FreesBlocksWithAllocatedSize) {
  // `SeedTestBlockAllocator::Dealloc` checks the size of each freed block.
  arena_.reset();
  EXPECT_THAT(live_blocks_, IsEmpty());
}

namespace {

// A stand-in for a map node type. `AllocateMessageValuedMapNode` only uses its
// size and alignment.
template <size_t kSize>
struct alignas(internal::ArenaAlignDefault::kAlign) FakeMapNode {
  char bytes[kSize];
};

// Tests message and non-message allocations around the end of the region
// covered by the seed of an arena's initial block. The block has an address
// alignment of exactly `kMinArenaSeedAlignment`, so its seed covers
// allocations starting up to `boundary()`, `kMinArenaSeedAlignment` bytes into
// it. Past that, the arena is unseeded until its next block.
class ArenaSeedBoundaryTest : public testing::Test {
 protected:
  static constexpr size_t kBlockSize = 1024;
  // The offset into the block of its first allocation, after the seed and the
  // block header.
  static constexpr size_t kFirstAllocOffset =
      internal::ArenaSeedPolicy::kArenaPtrSize +
      internal::SerialArena::kBlockHeaderSize;

  void SetUp() override {
    if (!internal::ArenaSeedPolicy::kEnableArenaSeeding) {
      GTEST_SKIP() << "Requires arena seeding.";
    }
  }

  char* boundary() { return block_ + kMinArenaSeedAlignment; }

  // Allocates non-message memory from the start of the block up to `end`, so
  // that the next allocation starts at `end`. Must be the first allocation.
  void FillTo(char* end) {
    ASSERT_NE(arena_.AllocateAligned(end - (block_ + kFirstAllocOffset)),
              nullptr);
  }

  internal::MessageAllocationResult AllocateMessage(size_t allocation_size) {
    return internal::ArenaTestPeer::AllocateMessage(arena_, allocation_size);
  }

  // Allocates a map node with a message value `value_offset` bytes into it.
  template <size_t kNodeSize>
  internal::MessageAllocationResult AllocateNode(uint32_t value_offset) {
    return internal::ArenaTestPeer::AllocateMessageValuedMapNode<
        FakeMapNode<kNodeSize>>(arena_, value_offset);
  }

  internal::SerialArena& serial() { return *internal::GetSerialArena(&arena_); }

  // Expects `res` to be at `ptr`, with the message `value_offset` bytes into it
  // covered by the block's seed.
  void ExpectCoveredByBlockSeed(const internal::MessageAllocationResult& res,
                                const char* ptr, size_t value_offset = 0) {
    EXPECT_EQ(res.ptr, ptr);
    EXPECT_EQ(res.encoded_arena_alignment.alignment(), kMinArenaSeedAlignment);
    EXPECT_EQ(FindArena(res, value_offset), &arena_);
  }

  // Expects `res` to have its own seed at `prefix`, directly before it.
  void ExpectPrefixed(const internal::MessageAllocationResult& res,
                      const char* prefix) {
    EXPECT_TRUE(IsSeededWith(prefix, arena_));
    EXPECT_EQ(res.ptr, prefix + internal::ArenaSeedPolicy::kArenaPtrSize);
    EXPECT_EQ(res.encoded_arena_alignment.alignment(),
              internal::ArenaAlignDefault::kAlign);
    EXPECT_EQ(FindArena(res), &arena_);
  }

  // Aligned to `2 * kMinArenaSeedAlignment`, so that `block_` has an address
  // alignment of exactly `kMinArenaSeedAlignment`.
  alignas(2 * kMinArenaSeedAlignment) char storage_[kMinArenaSeedAlignment +
                                                    kBlockSize];
  char* const block_ = storage_ + kMinArenaSeedAlignment;
  Arena arena_{block_, kBlockSize};
};

PB_TEST_F(ArenaSeedBoundaryTest, MessageEndingAtBoundaryUsesBlockSeed) {
  constexpr size_t kMessageSize = 64;
  FillTo(boundary() - kMessageSize);
  ExpectCoveredByBlockSeed(AllocateMessage(kMessageSize),
                           boundary() - kMessageSize);
}

PB_TEST_F(ArenaSeedBoundaryTest, MessageCrossingBoundaryUsesBlockSeed) {
  FillTo(boundary() - 16);
  ExpectCoveredByBlockSeed(AllocateMessage(/*allocation_size=*/64),
                           boundary() - 16);
}

PB_TEST_F(ArenaSeedBoundaryTest, MessageStartingAtBoundaryUsesBlockSeed) {
  FillTo(boundary());
  ExpectCoveredByBlockSeed(AllocateMessage(/*allocation_size=*/64), boundary());
}

PB_TEST_F(ArenaSeedBoundaryTest,
          MessageAfterMessageCrossingBoundaryIsPrefixed) {
  FillTo(boundary() - 16);
  AllocateMessage(/*allocation_size=*/64);
  ExpectPrefixed(AllocateMessage(/*allocation_size=*/64), boundary() + 48);
}

PB_TEST_F(ArenaSeedBoundaryTest,
          MessageAfterNonMessageCrossingBoundaryIsPrefixed) {
  FillTo(boundary() - 16);
  ASSERT_EQ(arena_.AllocateAligned(64), boundary() - 16);
  ExpectPrefixed(AllocateMessage(/*allocation_size=*/64), boundary() + 48);
}

PB_TEST_F(ArenaSeedBoundaryTest,
          MessageAfterOverAlignedAllocCrossingBoundaryIsPrefixed) {
  FillTo(boundary() - 16);
  // The allocation is padded up to `boundary()`, which is 64-byte aligned.
  ASSERT_EQ(arena_.AllocateAligned(64, 64), boundary());
  ExpectPrefixed(AllocateMessage(/*allocation_size=*/64), boundary() + 64);
}

PB_TEST_F(ArenaSeedBoundaryTest, MessageAfterTailGrownToBoundaryUsesBlockSeed) {
  FillTo(boundary() - 16);
  ASSERT_TRUE(serial().TryGrowTail(boundary() - 16, 16));
  ExpectCoveredByBlockSeed(AllocateMessage(/*allocation_size=*/64), boundary());
}

PB_TEST_F(ArenaSeedBoundaryTest,
          MessageAfterTailGrownAcrossBoundaryIsPrefixed) {
  FillTo(boundary() - 16);
  ASSERT_TRUE(serial().TryGrowTail(boundary() - 16, 64));
  ExpectPrefixed(AllocateMessage(/*allocation_size=*/64), boundary() + 48);
}

PB_TEST_F(ArenaSeedBoundaryTest,
          MessageAfterTailTrimmedBackAcrossBoundaryIsPrefixed) {
  FillTo(boundary() - 16);
  ASSERT_TRUE(serial().TryGrowTail(boundary() - 16, 64));
  ASSERT_TRUE(serial().TryTrimTail(boundary() + 48, boundary() - 16));
  // The arena stays unseeded until its next block, even though the tail is
  // back in range of the block's seed.
  ExpectPrefixed(AllocateMessage(/*allocation_size=*/64), boundary() - 16);
}

PB_TEST_F(ArenaSeedBoundaryTest, MapNodeUsesBlockSeed) {
  ExpectCoveredByBlockSeed(AllocateNode<64>(/*value_offset=*/16),
                           block_ + kFirstAllocOffset, /*value_offset=*/16);
}

PB_TEST_F(ArenaSeedBoundaryTest, MapNodeCrossingBoundaryReusesBlockSeed) {
  // The node crosses `boundary()`, but its value starts exactly at it, which is
  // still in reach of the block's seed.
  FillTo(boundary() - 16);
  ExpectCoveredByBlockSeed(AllocateNode<64>(/*value_offset=*/16),
                           boundary() - 16, /*value_offset=*/16);
}

PB_TEST_F(ArenaSeedBoundaryTest, MapNodeWhoseValueCrossesBoundaryIsSeeded) {
  // The node would start 16 bytes before `boundary()`, but its value would
  // start past it, out of reach of the block's seed.
  FillTo(boundary() - 16);
  const auto res = AllocateNode<64>(/*value_offset=*/32);

  // A new seed is placed at the next multiple of the smallest power of 2 that
  // lets the value reach it (`bit_ceil(value_offset + kArenaPtrSize)` = 64),
  // which is `boundary()`, and the node follows it.
  EXPECT_TRUE(IsSeededWith(boundary(), arena_));
  EXPECT_EQ(res.ptr, boundary() + internal::ArenaSeedPolicy::kArenaPtrSize);
  EXPECT_EQ(res.encoded_arena_alignment.alignment(), uintptr_t{64});
  EXPECT_EQ(FindArena(res, /*value_offset=*/32), &arena_);
}

// Tests a message allocation that doesn't fit in the arena's (user-provided)
// initial block, and so falls back to a new block from
// `SeedTestBlockAllocator`. The initial block is either seeded or unseeded, and
// the new block either aligned or misaligned for an arena seed.
class ArenaSeedNewBlockTest : public testing::Test {
 protected:
  static constexpr size_t kInitialBlockSize = 512;
  // Too large to fit in the initial block.
  static constexpr size_t kMessageSize = 1024;
  static_assert(kMessageSize > kInitialBlockSize);

  void SetUp() override {
    if (!internal::ArenaSeedPolicy::kEnableArenaSeeding) {
      GTEST_SKIP() << "Requires arena seeding.";
    }
    res_ = internal::ArenaTestPeer::AllocateMessage(*arena_, kMessageSize);
    ASSERT_EQ(live_blocks_.size(), 1);
    new_block_ = static_cast<char*>(live_blocks_.front().first);
  }

  ~ArenaSeedNewBlockTest() override {
    arena_.reset();
    SeedTestBlockAllocator::live_blocks = nullptr;
  }

  const size_t initial_offset_ = PB_TEST_CHOOSE_VALUE(
      (kAlignedOffset, kUnderalignedOffset), "initial", {"seeded", "unseeded"});
  const size_t new_block_offset_ =
      PB_TEST_CHOOSE_VALUE((kAlignedOffset, kUnderalignedOffset), "new_block",
                           {"aligned", "misaligned"});
  alignas(kMinArenaSeedAlignment) char storage_[kUnderalignedOffset +
                                                kInitialBlockSize];
  std::vector<std::pair<void*, size_t>> live_blocks_;
  const ArenaOptions options_ = InstallAllocator();
  std::optional<Arena> arena_{std::in_place, options_};
  internal::MessageAllocationResult res_ = {
      nullptr, internal::EncodedArenaAlignment::NoArena()};
  char* new_block_ = nullptr;

 private:
  ArenaOptions InstallAllocator() {
    SeedTestBlockAllocator::offset = new_block_offset_;
    SeedTestBlockAllocator::live_blocks = &live_blocks_;
    ArenaOptions options;
    options.initial_block = storage_ + initial_offset_;
    options.initial_block_size = kInitialBlockSize;
    options.block_alloc = &SeedTestBlockAllocator::Alloc;
    options.block_dealloc = &SeedTestBlockAllocator::Dealloc;
    return options;
  }
};

PB_TEST_F(ArenaSeedNewBlockTest, MessageFindsArena) {
  EXPECT_EQ(FindArena(res_), &*arena_);
}

PB_TEST_F(ArenaSeedNewBlockTest, MessageUsesNewBlockSeedOrPrefix) {
  if (new_block_offset_ == kAlignedOffset) {
    // The message is covered by the seed at the start of the new block.
    EXPECT_TRUE(IsSeededWith(new_block_, *arena_));
    EXPECT_EQ(res_.ptr, new_block_ + internal::ArenaSeedPolicy::kArenaPtrSize +
                            internal::SerialArena::kBlockHeaderSize);
    EXPECT_EQ(res_.encoded_arena_alignment.alignment(),
              internal::EncodedArenaAlignment::AddressAlignment(
                  reinterpret_cast<uintptr_t>(new_block_)));
  } else {
    // The new block has no seed, so the message gets a seed directly before it.
    char* prefix = new_block_ + internal::SerialArena::kBlockHeaderSize;
    EXPECT_TRUE(IsSeededWith(prefix, *arena_));
    EXPECT_EQ(res_.ptr, prefix + internal::ArenaSeedPolicy::kArenaPtrSize);
    EXPECT_EQ(res_.encoded_arena_alignment.alignment(),
              internal::ArenaAlignDefault::kAlign);
  }
}

TEST(ArenaSeedTest, FirstMessageInArenaWithoutInitialBlockFindsArena) {
  if (!internal::ArenaSeedPolicy::kEnableArenaSeeding) {
    GTEST_SKIP() << "Requires arena seeding.";
  }
  // The arena starts on the sentry block, so the message is allocated in a new
  // block, whose alignment (and so whether it is seeded) depends on `malloc`.
  Arena arena;
  const auto res = internal::ArenaTestPeer::AllocateMessage(arena, 64);
  EXPECT_EQ(FindArena(res), &arena);
  EXPECT_THAT(
      res.encoded_arena_alignment.alignment(),
      AnyOf(internal::ArenaAlignDefault::kAlign, Ge(kMinArenaSeedAlignment)));
}

}  // namespace


TEST_F(ArenaTest, StartingBlockSize) {
  Arena default_arena;
  EXPECT_EQ(0, default_arena.SpaceAllocated());

  // Allocate something to get starting block size.
  EXPECT_NE(Arena::CreateArray<char>(&default_arena, 1), nullptr);
  ArenaOptions options;
  // First block size should be the default starting block size.
  EXPECT_EQ(default_arena.SpaceAllocated(), options.start_block_size);

  // Use a custom starting block size.
  options.start_block_size *= 2;
  Arena custom_arena(options);
  EXPECT_NE(Arena::CreateArray<char>(&custom_arena, 1), nullptr);
  EXPECT_EQ(custom_arena.SpaceAllocated(), options.start_block_size);
}

TEST_F(ArenaTest, VeryLargeAllocIn32BitMode) {
  if (sizeof(size_t) != 4) {
    GTEST_SKIP() << "Only care about 32-bit mode.";
  }

  // We can't allocate more than ptrdiff_t, but we test that we actually attempt
  // to do it instead of somehow returning an invalid buffer.
  // We do that by crashing in the allocator if we see the very large request
  // and detecting the correct crash.

  ArenaOptions options;
  options.block_alloc = [](size_t n) -> void* {
    if (n > size_t{std::numeric_limits<ptrdiff_t>::max()}) return nullptr;
    return ::operator new(n);
  };
  options.block_dealloc = [](void* ptr, size_t n) { ::operator delete(ptr); };

  Arena arena(options);
  EXPECT_DEATH((void)arena.AllocateAligned(size_t{1} << 31),
               "Failed to allocate memory.");
}

TEST_F(ArenaTest, BlockSizeDoubling) {
  EXPECT_EQ(0, arena()->SpaceUsed());
  EXPECT_EQ(0, arena()->SpaceAllocated());

  // Allocate something to get initial block size.
  EXPECT_NE(Arena::CreateArray<char>(arena(), 1), nullptr);
  auto first_block_size = arena()->SpaceAllocated();

  // Keep allocating until space used increases.
  while (arena()->SpaceAllocated() == first_block_size) {
    EXPECT_NE(Arena::CreateArray<char>(arena(), 1), nullptr);
  }
  ASSERT_GT(arena()->SpaceAllocated(), first_block_size);
  auto second_block_size = (arena()->SpaceAllocated() - first_block_size);

  EXPECT_GE(second_block_size, 2 * first_block_size);
}

TEST_F(ArenaTest, Alignment) {
  for (int i = 0; i < 200; i++) {
    void* p = Arena::CreateArray<char>(arena(), i);
    ABSL_CHECK_EQ(reinterpret_cast<uintptr_t>(p) % 8, 0u) << i << ": " << p;
  }
}

TEST_F(ArenaTest, BlockSizeSmallerThanAllocation) {
  for (size_t i = 0; i <= 8; ++i) {
    ArenaOptions opt;
    opt.start_block_size = opt.max_block_size = i;
    Arena arena(opt);

    *Arena::Create<int64_t>(&arena) = 42;
    EXPECT_GE(arena.SpaceAllocated(), 8);
    EXPECT_EQ(8, arena.SpaceUsed());

    *Arena::Create<int64_t>(&arena) = 42;
    EXPECT_GE(arena.SpaceAllocated(), 16);
    EXPECT_EQ(16, arena.SpaceUsed());
  }
}

TEST_F(ArenaTest, GetArenaShouldReturnTheArenaForArenaAllocatedMessages) {
  ArenaMessage* message = Arena::Create<ArenaMessage>(arena());
  const ArenaMessage* const_pointer_to_message = message;
  EXPECT_EQ(arena(), message->GetArena());
  EXPECT_EQ(arena(), const_pointer_to_message->GetArena());

  // Test that the Message* / MessageLite* specialization SFINAE works.
  const Message* const_pointer_to_message_type = message;
  EXPECT_EQ(arena(), const_pointer_to_message_type->GetArena());
  const MessageLite* const_pointer_to_message_lite_type = message;
  EXPECT_EQ(arena(), const_pointer_to_message_lite_type->GetArena());
}

TEST_F(ArenaTest, GetArenaShouldReturnNullForNonArenaAllocatedMessages) {
  ArenaMessage message;
  const ArenaMessage* const_pointer_to_message = &message;
  EXPECT_EQ(nullptr, message.GetArena());
  EXPECT_EQ(nullptr, const_pointer_to_message->GetArena());
}

TEST_F(ArenaTest, AddCleanup) {
  for (int i = 0; i < 100; i++) {
    arena()->Own(new int);
  }
}

struct DestroyOrderRecorder {
  std::vector<int>* destroy_order;
  int i;

  DestroyOrderRecorder(std::vector<int>* destroy_order, int i)
      : destroy_order(destroy_order), i(i) {}
  ~DestroyOrderRecorder() { destroy_order->push_back(i); }
};

// TODO: we do not guarantee this behavior, but some users rely on
// it. We need to decide whether we want to guarantee this. In the meantime,
// user code should avoid adding new dependencies on this.
// Tests that when using an Arena from a single thread, objects are destroyed in
// reverse order from construction.
TEST_F(ArenaTest, CleanupDestructionOrder) {
  std::vector<int> destroy_order;
  {
    Arena arena;
    for (int i = 0; i < 3; i++) {
      EXPECT_NE(Arena::Create<DestroyOrderRecorder>(&arena, &destroy_order, i),
                nullptr);
    }
  }
  EXPECT_THAT(destroy_order, testing::ElementsAre(2, 1, 0));
}

TEST_F(ArenaTest, SpaceReuseForArraysSizeChecks) {
  // Limit to 1<<20 to avoid using too much memory on the test.
  for (int i = 0; i < 20; ++i) {
    SCOPED_TRACE(i);
    Arena arena;
    std::vector<void*> pointers;

    const size_t size = 16 << i;

    for (int j = 0; j < 10; ++j) {
      pointers.push_back(Arena::CreateArray<char>(&arena, size));
    }

    for (void* p : pointers) {
      internal::ArenaTestPeer::ReturnArrayMemory(&arena, p, size);
    }

    std::vector<void*> second_pointers;
    for (int j = 9; j != 0; --j) {
      second_pointers.push_back(Arena::CreateArray<char>(&arena, size));
    }

    // The arena will give us back the pointers we returned, except the first
    // one. That one becomes part of the freelist data structure.
    ASSERT_THAT(second_pointers,
                testing::UnorderedElementsAreArray(
                    std::vector<void*>(pointers.begin() + 1, pointers.end())));
  }
}

TEST_F(ArenaTest, SpaceReusePoisonsAndUnpoisonsMemory) {
  if constexpr (!internal::HasMemoryPoisoning()) {
    GTEST_SKIP() << "Memory poisoning not enabled.";
  }

  char buf[1024]{};
  constexpr int kSize = 32;
  {
    Arena arena(buf, sizeof(buf));
    std::vector<void*> pointers;
    for (int i = 0; i < 100; ++i) {
      void* p = Arena::CreateArray<char>(&arena, kSize);
      // Simulate other ASan client managing shadow memory.
      internal::PoisonMemoryRegion(p, kSize);
      internal::UnpoisonMemoryRegion(p, kSize - 4);
      pointers.push_back(p);
    }
    for (void* p : pointers) {
      internal::ArenaTestPeer::ReturnArrayMemory(&arena, p, kSize);
      // The first one is not poisoned because it becomes the freelist.
      if (p != pointers[0]) {
        EXPECT_TRUE(internal::IsMemoryPoisoned(p));
      }
    }

    bool found_poison = false;
    for (char& c : buf) {
      if (internal::IsMemoryPoisoned(&c)) {
        found_poison = true;
        break;
      }
    }
    EXPECT_TRUE(found_poison);
  }

  // Should not be poisoned after destruction.
  for (char& c : buf) {
    ASSERT_FALSE(internal::IsMemoryPoisoned(&c));
  }
}

TEST_F(ArenaTest, TryGrowTailSuccess) {
  internal::SerialArena* serial = internal::GetSerialArena(arena());
  ASSERT_NE(serial, nullptr);

  // Allocate an initial aligned buffer.
  constexpr size_t kInitialSize = 32;
  char* p = Arena::CreateArray<char>(arena(), kInitialSize);
  ASSERT_NE(p, nullptr);

  const uint64_t initial_space_used = arena()->SpaceUsed();

  // Grow tail once.
  constexpr size_t kGrowth1 = 64;
  EXPECT_TRUE(serial->TryGrowTail(p + kInitialSize, kGrowth1));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used + kGrowth1);

  // Grow tail again.
  constexpr size_t kGrowth2 = 128;
  EXPECT_TRUE(serial->TryGrowTail(p + kInitialSize + kGrowth1, kGrowth2));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used + kGrowth1 + kGrowth2);

  // Growth by 0 bytes at the tail should succeed and not change space used.
  EXPECT_TRUE(serial->TryGrowTail(p + kInitialSize + kGrowth1 + kGrowth2, 0));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used + kGrowth1 + kGrowth2);

  // The next allocation from the arena must be contiguous with the grown
  // buffer.
  char* next = Arena::CreateArray<char>(arena(), 8);
  EXPECT_EQ(next, p + kInitialSize + kGrowth1 + kGrowth2);
}

TEST_F(ArenaTest, TryGrowTailFailsWhenNotAtTail) {
  internal::SerialArena* serial = internal::GetSerialArena(arena());
  ASSERT_NE(serial, nullptr);

  char* p1 = Arena::CreateArray<char>(arena(), 32);
  ASSERT_NE(p1, nullptr);

  // Random or misaligned pointers should fail.
  EXPECT_FALSE(serial->TryGrowTail(nullptr, 16));
  EXPECT_FALSE(serial->TryGrowTail(p1, 16));
  EXPECT_FALSE(serial->TryGrowTail(p1 + 16, 16));
  EXPECT_FALSE(serial->TryGrowTail(p1 + 31, 16));
  EXPECT_FALSE(serial->TryGrowTail(p1 + 33, 16));

  // A second allocation moves the tail pointer.
  char* p2 = Arena::CreateArray<char>(arena(), 32);
  ASSERT_NE(p2, nullptr);

  // p1 is no longer at the tail, so TryGrowTail must fail.
  EXPECT_FALSE(serial->TryGrowTail(p1 + 32, 16));

  // But p2 is at the tail, so growing p2 should succeed.
  EXPECT_TRUE(serial->TryGrowTail(p2 + 32, 16));
}

TEST_F(ArenaTest, TryGrowTailFailsWhenInsufficientSpace) {
  alignas(8) char buf[256];
  Arena arena(buf, sizeof(buf));
  internal::SerialArena* serial = internal::GetSerialArena(&arena);
  ASSERT_NE(serial, nullptr);

  constexpr size_t kInitialSize = 32;
  char* p = Arena::CreateArray<char>(&arena, kInitialSize);
  ASSERT_NE(p, nullptr);

  // Request growth that exceeds the remaining block space.
  EXPECT_FALSE(serial->TryGrowTail(p + kInitialSize, sizeof(buf)));

  // Verify that the failed attempt did not mutate the tail pointer:
  // a smaller growth that fits within the buffer should still succeed.
  EXPECT_TRUE(serial->TryGrowTail(p + kInitialSize, 16));
}

TEST_F(ArenaTest, TryTrimTailSuccess) {
  internal::SerialArena* serial = internal::GetSerialArena(arena());

  // Allocate an initial aligned buffer.
  constexpr size_t kInitialSize = 256;
  char* p = Arena::CreateArray<char>(arena(), kInitialSize);

  const uint64_t initial_space_used = arena()->SpaceUsed();

  // Trim tail once.
  constexpr size_t kTrim1 = 64;
  EXPECT_TRUE(serial->TryTrimTail(p + kInitialSize, p + kInitialSize - kTrim1));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1);

  // Trim tail again.
  constexpr size_t kTrim2 = 128;
  EXPECT_TRUE(serial->TryTrimTail(p + kInitialSize - kTrim1,
                                  p + kInitialSize - kTrim1 - kTrim2));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1 - kTrim2);

  // Trimming by 0 bytes at the tail should succeed and not change space used.
  EXPECT_TRUE(serial->TryTrimTail(p + kInitialSize - kTrim1 - kTrim2,
                                  p + kInitialSize - kTrim1 - kTrim2));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1 - kTrim2);

  // The next allocation from the arena must be contiguous with the trimmed
  // buffer.
  char* next = Arena::CreateArray<char>(arena(), 16);
  EXPECT_EQ(next, p + kInitialSize - kTrim1 - kTrim2);
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1 - kTrim2 + 16);

  // Trimming the next allocation should also work.
  EXPECT_TRUE(serial->TryTrimTail(next + 16, next));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1 - kTrim2);

  // We can also grow the tail after trimming.
  EXPECT_TRUE(serial->TryGrowTail(p + kInitialSize - kTrim1 - kTrim2, kTrim2));
  EXPECT_EQ(arena()->SpaceUsed(), initial_space_used - kTrim1);
}

TEST_F(ArenaTest, TryTrimTailFailsWhenNotAtTail) {
  internal::SerialArena* serial = internal::GetSerialArena(arena());

  char* p1 = Arena::CreateArray<char>(arena(), 32);

  // Random or misaligned pointers should fail.
  EXPECT_FALSE(serial->TryTrimTail(p1, p1));
  EXPECT_FALSE(serial->TryTrimTail(p1 + 16, p1));
  EXPECT_FALSE(serial->TryTrimTail(p1 + 31, p1));
  EXPECT_FALSE(serial->TryTrimTail(p1 + 33, p1));

  // A second allocation moves the tail pointer.
  char* p2 = Arena::CreateArray<char>(arena(), 32);

  // p1 is no longer at the tail, so TryTrimTail must fail.
  EXPECT_FALSE(serial->TryTrimTail(p1 + 32, p1 + 16));

  // But p2 is at the tail, so trimming p2 should succeed.
  EXPECT_TRUE(serial->TryTrimTail(p2 + 32, p2 + 16));
}

#if GTEST_HAS_DEATH_TEST
TEST_F(ArenaTest, TryTrimTailDchecks) {
  internal::SerialArena* serial = internal::GetSerialArena(arena());

  constexpr size_t kInitialSize = 32;
  char* p = Arena::CreateArray<char>(arena(), kInitialSize);

  // desired_end not in the block
  EXPECT_DEBUG_DEATH(serial->TryTrimTail(p + kInitialSize, nullptr),
                     "head.*<=.*desired_end");

  // desired_end > alloc_end
  EXPECT_DEBUG_DEATH(
      serial->TryTrimTail(p + kInitialSize, p + kInitialSize + 16),
      "desired_end <= alloc_end");

  // desired_end not aligned
  EXPECT_DEBUG_DEATH(
      serial->TryTrimTail(p + kInitialSize, p + kInitialSize - 1), "IsAligned");
}
#endif

TEST_F(ArenaTest, TryTrimTailPoisonsTrimmedMemory) {
  if constexpr (!internal::HasMemoryPoisoning()) {
    GTEST_SKIP() << "Memory poisoning not enabled.";
  }

  internal::SerialArena* serial = internal::GetSerialArena(arena());

  constexpr size_t kInitialSize = 64;
  char* p = Arena::CreateArray<char>(arena(), kInitialSize);

  // Initially, the allocated buffer is unpoisoned.
  for (size_t i = 0; i < kInitialSize; ++i) {
    EXPECT_FALSE(internal::IsMemoryPoisoned(p + i));
  }

  // Trim the tail by 32 bytes.
  constexpr size_t kTrim = 32;
  EXPECT_TRUE(serial->TryTrimTail(p + kInitialSize, p + kInitialSize - kTrim));

  // The retained part remains unpoisoned.
  for (size_t i = 0; i < kInitialSize - kTrim; ++i) {
    EXPECT_FALSE(internal::IsMemoryPoisoned(p + i));
  }

  // The trimmed part must now be poisoned.
  for (size_t i = kInitialSize - kTrim; i < kInitialSize; ++i) {
    EXPECT_TRUE(internal::IsMemoryPoisoned(p + i));
  }
}

class ArenaUniquePtrTest : public testing::TestWithParam<bool> {
 protected:
  Arena* GetArena() {
    if (GetParam()) {
      return &arena_;
    } else {
      return nullptr;
    }
  }

 private:
  Arena arena_;
};

INSTANTIATE_TEST_SUITE_P(ArenaUniquePtrHeap, ArenaUniquePtrTest,
                         testing::Values(false));
INSTANTIATE_TEST_SUITE_P(ArenaUniquePtrArena, ArenaUniquePtrTest,
                         testing::Values(true));

TEST_P(ArenaUniquePtrTest, Typedefs) {
  EXPECT_TRUE((std::is_same_v<Arena::UniquePtr<int>::pointer, int*>));
  EXPECT_TRUE((std::is_same_v<Arena::UniquePtr<const TestAllTypes>::pointer,
                              const TestAllTypes*>));
  EXPECT_TRUE(
      (std::is_same_v<Arena::UniquePtr<const int>::element_type, const int>));
  EXPECT_TRUE((std::is_same_v<Arena::UniquePtr<TestAllTypes>::element_type,
                              TestAllTypes>));
}

TEST_P(ArenaUniquePtrTest, DefaultConstructor) {
  using Ptr = Arena::UniquePtr<int>;

  Ptr ptr;
  EXPECT_FALSE(ptr);
  EXPECT_EQ(nullptr, ptr.get());
  EXPECT_EQ(nullptr, ptr.GetOwningArena());

  Ptr ptr2 = nullptr;
  EXPECT_FALSE(ptr2);
  EXPECT_EQ(nullptr, ptr2.get());
  EXPECT_EQ(nullptr, ptr2.GetOwningArena());
}

TEST_P(ArenaUniquePtrTest, StdUniquePtrConstructor) {
  using Ptr = Arena::UniquePtr<int>;

  auto std_ptr = std::make_unique<int>(7);
  int* raw = std_ptr.get();

  Ptr ptr = std::move(std_ptr);
  EXPECT_TRUE(ptr);
  EXPECT_THAT(ptr, Pointee(7));
  EXPECT_EQ(raw, ptr.get());
  EXPECT_EQ(nullptr, ptr.GetOwningArena());
}

TEST_P(ArenaUniquePtrTest, UnsafeWrapUniquePtr) {
  auto* raw = Arena::Create<int>(GetArena(), 7);
  Arena::UniquePtr<int> ptr = Arena::UnsafeWrapUniquePtr(GetArena(), raw);
  EXPECT_EQ(raw, ptr.get());

  // It should be properly cleaned up in the heap case. Otherwise, the leak
  // checker would see the memory leak.
}

TEST_P(ArenaUniquePtrTest, MoveConstruct) {
  Arena::UniquePtr<TestAllTypes> msg =
      Arena::MakeUnique<TestAllTypes>(GetArena());

  auto* raw = msg.get();
  auto other = std::move(msg);
  EXPECT_EQ(raw, other.get());
  EXPECT_EQ(GetArena(), other.GetOwningArena());

  EXPECT_TRUE(msg == nullptr);

  // Here we test the status quo. UniquePtr does not specify if the arena is
  // kept after a move.
  EXPECT_EQ(GetArena(), msg.GetOwningArena());
}

TEST_P(ArenaUniquePtrTest, MoveAssign) {
  Arena::UniquePtr<TestAllTypes> msg =
      Arena::MakeUnique<TestAllTypes>(GetArena());

  auto* raw = msg.get();
  Arena::UniquePtr<TestAllTypes> other;
  other = std::move(msg);
  EXPECT_EQ(raw, other.get());
  EXPECT_EQ(GetArena(), other.GetOwningArena());

  EXPECT_TRUE(msg == nullptr);
  // Here we test the status quo. UniquePtr does not specify if the arena is
  // kept after a move.
  EXPECT_EQ(GetArena(), msg.GetOwningArena());
}

TEST_P(ArenaUniquePtrTest, ConversionConstructor) {
  Arena::UniquePtr<TestAllTypes> ptr =
      Arena::MakeUnique<TestAllTypes>(GetArena());
  TestAllTypes* raw = ptr.get();

  // Conversion to base
  Arena::UniquePtr<Message> base = std::move(ptr);
  EXPECT_EQ(raw, base.get());

  // Conversion to const
  Arena::UniquePtr<const Message> cbase = std::move(base);
  EXPECT_EQ(raw, cbase.get());
}

TEST_P(ArenaUniquePtrTest, ConversionAssignment) {
  Arena::UniquePtr<TestAllTypes> ptr =
      Arena::MakeUnique<TestAllTypes>(GetArena());
  Arena::UniquePtr<Message> base;
  Arena::UniquePtr<const Message> cbase;

  TestAllTypes* raw = ptr.get();

  // Conversion to base
  base = std::move(ptr);
  EXPECT_EQ(raw, base.get());

  // Conversion to const
  cbase = std::move(base);
  EXPECT_EQ(raw, cbase.get());
}

TEST_P(ArenaUniquePtrTest, ConstPointerType) {
  Arena::UniquePtr<const int> ptr = Arena::MakeUnique<int>(GetArena());
  EXPECT_TRUE((std::is_same_v<decltype(*ptr), const int&>));
  EXPECT_TRUE((std::is_same_v<decltype(ptr.get()), const int*>));
  EXPECT_TRUE((std::is_same_v<decltype(ptr.operator->()), const int*>));
}

TEST_P(ArenaUniquePtrTest, Reset) {
  using Ptr = Arena::UniquePtr<int>;
  auto make = [] {
    Ptr ptr = std::make_unique<int>(3);
    ABSL_CHECK(ptr);
    ABSL_CHECK_NE(nullptr, ptr.get());
    return ptr;
  };

  Ptr ptr = make();
  ptr = nullptr;
  EXPECT_FALSE(ptr);
  EXPECT_EQ(nullptr, ptr.get());

  ptr = make();
  ptr.reset();
  EXPECT_FALSE(ptr);
  EXPECT_EQ(nullptr, ptr.get());

  ptr = make();
  ptr.reset(nullptr);
  EXPECT_FALSE(ptr);
  EXPECT_EQ(nullptr, ptr.get());
}

TEST_P(ArenaUniquePtrTest, Swap) {
  Arena::UniquePtr<int> a = Arena::MakeUnique<int>(GetArena(), 3);
  Arena::UniquePtr<int> b = std::make_unique<int>(7);

  ASSERT_THAT(a, Pointee(3));
  ASSERT_THAT(b, Pointee(7));
  ASSERT_EQ(GetArena(), a.GetOwningArena());
  ASSERT_EQ(nullptr, b.GetOwningArena());

  a.swap(b);
  EXPECT_THAT(a, Pointee(7));
  EXPECT_THAT(b, Pointee(3));
  EXPECT_EQ(nullptr, a.GetOwningArena());
  EXPECT_EQ(GetArena(), b.GetOwningArena());

  swap(a, b);
  EXPECT_THAT(a, Pointee(3));
  EXPECT_THAT(b, Pointee(7));
  EXPECT_EQ(GetArena(), a.GetOwningArena());
  EXPECT_EQ(nullptr, b.GetOwningArena());
}

TEST_P(ArenaUniquePtrTest, InvalidOperations) {
  // Not copyable
  EXPECT_FALSE(std::is_copy_constructible_v<Arena::UniquePtr<int>>);
  EXPECT_FALSE(std::is_copy_assignable_v<Arena::UniquePtr<int>>);

  // Can't assign directly from raw pointer
  EXPECT_FALSE((std::is_constructible_v<Arena::UniquePtr<int>, int*>));
  EXPECT_FALSE((std::is_assignable_v<Arena::UniquePtr<int>, int*>));

  // We can't downcast or drop const
  EXPECT_FALSE((std::is_constructible_v<Arena::UniquePtr<TestAllTypes>,
                                        Arena::UniquePtr<const TestAllTypes>>));
  EXPECT_FALSE((std::is_assignable_v<Arena::UniquePtr<TestAllTypes>,
                                     Arena::UniquePtr<const TestAllTypes>>));
  EXPECT_FALSE((std::is_constructible_v<Arena::UniquePtr<TestAllTypes>,
                                        Arena::UniquePtr<Message>>));
  EXPECT_FALSE((std::is_assignable_v<Arena::UniquePtr<TestAllTypes>,
                                     Arena::UniquePtr<Message>>));

  // Not constructible from unique_ptr with non-default deleters.
  struct MyDeleter {};
  EXPECT_FALSE((std::is_constructible_v<Arena::UniquePtr<int>,
                                        std::unique_ptr<int, MyDeleter>>));

  const auto call_reset =
      [](auto in) -> decltype(std::declval<Arena::UniquePtr<int>>().reset(in)) {
  };
  // Verify the callable
  ASSERT_TRUE((std::is_invocable_v<decltype(call_reset), std::nullptr_t>));
  // Try it with int*
  EXPECT_FALSE((std::is_invocable_v<decltype(call_reset), int*>));
}

TEST_P(ArenaUniquePtrTest, MakeUniqueSimpleType) {
  Arena::UniquePtr<int> int_p = Arena::MakeUnique<int>(GetArena());
  EXPECT_THAT(int_p, Pointee(0));
  EXPECT_EQ(int_p.GetOwningArena(), GetArena());

  int_p = Arena::MakeUnique<int>(GetArena(), 7);
  EXPECT_THAT(int_p, Pointee(7));
  EXPECT_EQ(int_p.GetOwningArena(), GetArena());
}

TEST_P(ArenaUniquePtrTest, MakeUniqueMessage) {
  Arena::UniquePtr<TestAllTypes> msg =
      Arena::MakeUnique<TestAllTypes>(GetArena());

  EXPECT_EQ(msg->optional_int32(), 0);
  msg->set_optional_int32(100);
  EXPECT_EQ(msg->optional_int32(), 100);
  EXPECT_EQ(msg.GetOwningArena(), GetArena());
  EXPECT_EQ(msg->GetArena(), GetArena());

  auto copy = Arena::MakeUnique<TestAllTypes>(GetArena(), *msg);
  EXPECT_EQ(copy->optional_int32(), 100);
  EXPECT_EQ(copy.GetOwningArena(), GetArena());
  EXPECT_EQ(copy->GetArena(), GetArena());
}

TEST_P(ArenaUniquePtrTest, MakeUniqueRepeated) {
  auto bools = Arena::MakeUnique<RepeatedField<bool>>(GetArena());
  bools->Add(true);
  bools->Add(false);
  EXPECT_THAT(bools, Pointee(ElementsAre(true, false)));
  EXPECT_EQ(bools.GetOwningArena(), GetArena());
  EXPECT_EQ(bools->GetArena(), GetArena());

  auto msgs = Arena::MakeUnique<RepeatedPtrField<TestAllTypes>>(GetArena());
  EXPECT_EQ(msgs.GetOwningArena(), GetArena());
  EXPECT_EQ(msgs->Add()->GetArena(), GetArena());
}

TEST_P(ArenaUniquePtrTest, TryHeapRelease) {
  Arena::UniquePtr<int> ptr = Arena::MakeUnique<int>(GetArena(), 7);

  auto released = ptr.try_heap_release();
  if (GetArena() == nullptr) {
    EXPECT_THAT(released, Optional(Pointee(7)));
    EXPECT_TRUE(ptr == nullptr);
    // A second release fails. There is nothing to release.
    EXPECT_EQ(ptr.try_heap_release(), std::nullopt);
  } else {
    EXPECT_EQ(released, std::nullopt);
    EXPECT_THAT(ptr, Pointee(7));
  }
}

TEST_P(ArenaUniquePtrTest, TryAsArenaPtr) {
  Arena::UniquePtr<int> unique = Arena::MakeUnique<int>(GetArena(), 7);

  auto ptr = unique.try_as_arena_ptr();

  // Not modified.
  EXPECT_THAT(unique, Pointee(7));

  if (GetArena() == nullptr) {
    EXPECT_EQ(ptr, std::nullopt);
  } else {
    EXPECT_THAT(ptr, Optional(Pointee(7)));
  }

  // A null instance would fail even if it has an arena.
  EXPECT_EQ(Arena::UnsafeWrapUniquePtr(GetArena(), static_cast<int*>(nullptr))
                .try_as_arena_ptr(),
            std::nullopt);
}


TEST_P(ArenaUniquePtrTest, AbslStringify) {
  Arena::UniquePtr<int> ptr = Arena::MakeUnique<int>(GetArena(), 4);
  EXPECT_EQ(absl::StrCat(ptr), absl::StrFormat("%p", ptr.get()));

  Arena::UniquePtr<TestAllTypes> msg =
      Arena::MakeUnique<TestAllTypes>(GetArena());
  msg->set_optional_int32(11);
  EXPECT_EQ(absl::StrCat(msg),
            absl::StrFormat("points to (%p) with value <%v>", msg.get(), *msg));

  EXPECT_EQ(absl::StrCat(Arena::UniquePtr<int>()), absl::StrFormat("(nil)"));
  EXPECT_EQ(absl::StrCat(Arena::UniquePtr<TestAllTypes>()),
            absl::StrFormat("(nil)"));
}

TEST_P(ArenaUniquePtrTest, AbslHashValue) {
  Arena::UniquePtr<int> ptr1 = Arena::MakeUnique<int>(GetArena(), 3);

  Arena always_arena;
  Arena::Ptr<int> ptr2 = always_arena.Make<int>(8);

  EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly(std::forward_as_tuple(
      // From UniquePtr<>
      ptr1, ptr1.get(),
      // From Ptr<>
      ptr2, ptr2.get(), Arena::UniquePtr<int>(ptr2),
      // null
      Arena::UniquePtr<int>(), static_cast<int*>(nullptr), nullptr)));
}

TEST_P(ArenaUniquePtrTest, AbslHashTableHeterogeneousSupport) {
  absl::flat_hash_set<Arena::UniquePtr<int>> set;
  for (int i = 0; i < 10; ++i) {
    set.insert(Arena::MakeUnique<int>(GetArena(), i));
  }

  if (GetArena() != nullptr) {
    Arena::Ptr<int> ptr = GetArena()->Make<int>();
    EXPECT_FALSE(set.contains(ptr));
    set.insert(ptr);
    EXPECT_TRUE(set.contains(ptr));
  }

  auto it = set.begin();

  // Query via UniquePtr
  EXPECT_TRUE(set.contains(*it));
  ++it;
  // Query via T*
  EXPECT_TRUE(set.contains(it->get()));

  // Some negatives just to make sure
  auto outside = Arena::MakeUnique<int>(GetArena());
  EXPECT_FALSE(set.contains(outside));
  EXPECT_FALSE(set.contains(outside.get()));

  EXPECT_FALSE(set.contains(Arena::UniquePtr<int>()));
  EXPECT_FALSE(set.contains(nullptr));
  EXPECT_FALSE(set.contains(static_cast<int*>(nullptr)));
  set.insert(Arena::UniquePtr<int>());
  EXPECT_TRUE(set.contains(Arena::UniquePtr<int>()));
  EXPECT_TRUE(set.contains(nullptr));
  EXPECT_TRUE(set.contains(static_cast<int*>(nullptr)));
}

TEST(ArenaPtrTest, Typedefs) {
  EXPECT_TRUE((std::is_same_v<Arena::Ptr<int>::pointer, int*>));
  EXPECT_TRUE((std::is_same_v<Arena::Ptr<const TestAllTypes>::pointer,
                              const TestAllTypes*>));
  EXPECT_TRUE((std::is_same_v<Arena::Ptr<const int>::element_type, const int>));
  EXPECT_TRUE(
      (std::is_same_v<Arena::Ptr<TestAllTypes>::element_type, TestAllTypes>));
}

TEST(ArenaPtrTest, MakeCopyAssign) {
  Arena arena;

  Arena::Ptr<int> ptr = arena.Make<int>(4);
  auto* raw = ptr.get();
  EXPECT_THAT(ptr, Pointee(4));
  // We can copy it
  auto copy = ptr;
  EXPECT_EQ(ptr.get(), copy.get());
  EXPECT_EQ(raw, copy.get());

  // Move is just copy
  auto move = std::move(ptr);
  EXPECT_EQ(ptr.get(), move.get());
  EXPECT_EQ(raw, move.get());

  Arena::Ptr<int> ptr2 = arena.Make<int>(7);
  auto* raw2 = ptr2.get();

  // Assign
  copy = ptr2;
  move = ptr2;
  EXPECT_EQ(raw, ptr.get());
  EXPECT_EQ(raw2, ptr2.get());
  EXPECT_EQ(raw2, copy.get());
  EXPECT_EQ(raw2, move.get());
}

TEST(ArenaPtrTest, ConversionConstructor) {
  Arena arena;
  Arena::Ptr<TestAllTypes> ptr = arena.Make<TestAllTypes>();
  TestAllTypes* raw = ptr.get();

  // Conversion to base
  Arena::Ptr<Message> base = ptr;
  EXPECT_EQ(raw, base.get());

  // Conversion to const
  Arena::Ptr<const Message> cbase = base;
  EXPECT_EQ(raw, cbase.get());
}

TEST(ArenaPtrTest, ConversionAssignment) {
  Arena arena;
  Arena::Ptr<TestAllTypes> ptr = arena.Arena::Make<TestAllTypes>();
  Arena::Ptr<Message> base = arena.Arena::Make<TestAllTypes>();
  Arena::Ptr<const Message> cbase = arena.Arena::Make<TestAllTypes>();

  TestAllTypes* raw = ptr.get();

  EXPECT_NE(raw, base.get());
  EXPECT_NE(raw, cbase.get());

  // Conversion to base
  base = ptr;
  EXPECT_EQ(raw, base.get());

  // Conversion to const
  cbase = base;
  EXPECT_EQ(raw, cbase.get());
}

TEST(ArenaPtrTest, ConstPointerType) {
  Arena arena;
  Arena::Ptr<const int> ptr = arena.Make<int>();
  EXPECT_TRUE((std::is_same_v<decltype(*ptr), const int&>));
  EXPECT_TRUE((std::is_same_v<decltype(ptr.get()), const int*>));
  EXPECT_TRUE((std::is_same_v<decltype(ptr.operator->()), const int*>));
}

TEST(ArenaPtrTest, Swap) {
  Arena arena;
  Arena::Ptr<int> a = arena.Make<int>(3);
  Arena arena2;
  Arena::Ptr<int> b = arena2.Make<int>(7);

  ASSERT_THAT(a, Pointee(3));
  ASSERT_THAT(b, Pointee(7));
  ASSERT_EQ(&arena, a.GetOwningArena());
  ASSERT_EQ(&arena2, b.GetOwningArena());

  a.swap(b);
  EXPECT_THAT(a, Pointee(7));
  EXPECT_THAT(b, Pointee(3));
  ASSERT_EQ(&arena2, a.GetOwningArena());
  ASSERT_EQ(&arena, b.GetOwningArena());

  swap(a, b);
  EXPECT_THAT(a, Pointee(3));
  EXPECT_THAT(b, Pointee(7));
  ASSERT_EQ(&arena, a.GetOwningArena());
  ASSERT_EQ(&arena2, b.GetOwningArena());
}

template <typename LHS, typename RHS, typename Cmp>
void CrossProductCmp(const LHS& value1, const RHS& value2, Cmp cmp) {
  const auto cmp_rhs = [&](const auto& lhs) {
    std::apply([&](const auto&... all_rhs) { (cmp(lhs, all_rhs), ...); },
               value2);
  };
  std::apply([&](const auto&... all_lhs) { (cmp_rhs(all_lhs), ...); }, value1);
}

TEST(ArenaPtrTest, Comparison) {
  Arena arena;
  Arena::Ptr<int> ptr1 = arena.Make<int>();
  Arena::Ptr<int> ptr2 = arena.Make<int>();

  auto ptr1_tuple =
      std::make_tuple(ptr1, Arena::UniquePtr<int>(ptr1), ptr1.get());
  auto ptr2_tuple =
      std::make_tuple(ptr2, Arena::UniquePtr<int>(ptr2), ptr2.get());


  CrossProductCmp(ptr1_tuple, ptr1_tuple, [](const auto& a, const auto& b) {
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a != b);
  });
  CrossProductCmp(ptr1_tuple, ptr2_tuple, [](const auto& a, const auto& b) {
    EXPECT_FALSE(a == b);
    EXPECT_FALSE(b == a);
    EXPECT_TRUE(a != b);
    EXPECT_TRUE(b != a);
  });

  CrossProductCmp(ptr1_tuple, std::make_tuple(nullptr),
                  [](const auto& a, const auto& b) {
                    EXPECT_FALSE(a == b);
                    EXPECT_FALSE(b == a);
                    EXPECT_TRUE(a != b);
                    EXPECT_TRUE(b != a);
                  });
  EXPECT_TRUE(Arena::UniquePtr<int>() == nullptr);
  EXPECT_FALSE(Arena::UniquePtr<int>() != nullptr);
}

TEST(ArenaPtrTest, AbslStringify) {
  Arena arena;
  Arena::Ptr<int> ptr = arena.Make<int>(4);
  EXPECT_EQ(absl::StrCat(ptr), absl::StrFormat("%p", ptr.get()));

  Arena::Ptr<TestAllTypes> msg = arena.Make<TestAllTypes>();
  msg->set_optional_int32(11);
  EXPECT_EQ(absl::StrCat(msg),
            absl::StrFormat("points to (%p) with value <%v>", msg.get(), *msg));
}

TEST(ArenaPtrTest, AbslHashTableHeterogeneousSupport) {
  Arena arena;
  absl::flat_hash_set<Arena::Ptr<int>> set;
  for (int i = 0; i < 10; ++i) {
    set.insert(arena.Make<int>(i));
  }

  auto it = set.begin();

  // Query via Ptr
  EXPECT_TRUE(set.contains(*it));
  ++it;
  // Query via T*
  EXPECT_TRUE(set.contains(it->get()));
  ++it;
  // Query via UniquePtr
  EXPECT_TRUE(set.contains(Arena::UniquePtr<int>(*it)));

  // Some negatives just to make sure
  auto outside = arena.Make<int>();
  EXPECT_FALSE(set.contains(outside));
  EXPECT_FALSE(set.contains(outside.get()));
  EXPECT_FALSE(set.contains(Arena::UniquePtr<int>(outside)));

  // null is never there.
  EXPECT_FALSE(set.contains(Arena::UniquePtr<int>()));
  EXPECT_FALSE(set.contains(nullptr));
  EXPECT_FALSE(set.contains(static_cast<int*>(nullptr)));
}

TEST(ArenaPtrTest, ClassIsABIEfficient) {
  // We verify that the type can be passed in registers in the Itanium ABI when
  // using clang.
#if ABSL_HAVE_BUILTIN(__is_trivially_relocatable)
  struct ABSL_ATTRIBUTE_TRIVIAL_ABI Probe {
    ~Probe() = default;
    std::unique_ptr<int> p1;
    void* p2;
  };
  // But only check if it is currently enabled.
  if (__is_trivially_relocatable(Probe)) {
    EXPECT_TRUE(__is_trivially_relocatable(Arena::UniquePtr<TestAllTypes>));
    EXPECT_TRUE(__is_trivially_relocatable(Arena::Ptr<TestAllTypes>));
  }
#endif
  EXPECT_LE(sizeof(Arena::UniquePtr<TestAllTypes>), 2 * sizeof(void*));
  EXPECT_LE(sizeof(Arena::Ptr<TestAllTypes>), 2 * sizeof(void*));
}



}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
