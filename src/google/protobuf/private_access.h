// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_PRIVATE_ACCESS_H__
#define GOOGLE_PROTOBUF_PRIVATE_ACCESS_H__

#include <type_traits>

namespace google {
namespace protobuf {

class Arena;
class MessageLite;

namespace internal {

struct ClassDataPrefix;
struct ClassData;
class ExtensionSet;
class ThreadSafeArena;

// Provides access to private members of Protobuf classes to connect internal
// runtime components without making those members public.
//
// Keep this struct free of implementation logic: only add thin forwarding
// trampolines (typically inline templates, or out-of-line declarations when
// needed to avoid header dependencies), type aliases, or simple member
// accessors. Put actual logic in private methods on the target class.
struct PrivateAccess {
  template <typename T, int number>
  static constexpr bool IsLazyField() {
    constexpr auto l =
        [](auto& msg) -> decltype(msg._lazy_internal_mutable(
                          std::integral_constant<int, number>{})) {};
    return std::is_invocable_v<decltype(l), T&>;
  }

  template <int number, typename T>
  static auto& MutableLazy(T& msg) {
    return msg._lazy_internal_mutable(std::integral_constant<int, number>{});
  }

  template <typename MessageT>
  static auto& GetInternalMetadata(MessageT& msg) {
    return msg._internal_metadata_;
  }

  // Returns the `ClassDataPrefix` for the given message. If the concrete
  // message type is known, this returns a compile-time constant. Otherwise,
  // `ClassDataPrefix` is loaded from `MessageLite::GetClassDataPrefix()`.
  template <typename MessageT>
  static const ClassDataPrefix* GetClassDataPrefix(const MessageT& msg);

  template <typename T>
  static auto& GetExtensionSet(T& msg) {
    return msg._impl_._extensions_;
  }

  // Defined in extension_set.cc
  static ExtensionSet* GetExtensionSet(MessageLite& msg);
  static const ExtensionSet* GetExtensionSet(const MessageLite& msg);

  template <typename T>
  static void TrackerOnGetMetadata() {
    T::Impl_::TrackerOnGetMetadata();
  }

  template <typename T>
  static constexpr auto GenerateClassData() {
    return T::_Internal::GenerateClassData();
  }

  template <typename T>
  static constexpr auto GenerateParseTable(
      const ::google::protobuf::internal::ClassData* class_data) {
    return T::_Internal::GenerateParseTable(class_data);
  }

  template <typename T>
  static constexpr decltype(auto) FullMessageName() {
    return T::FullMessageName();
  }

  // Defined in arena.h
  static constexpr ThreadSafeArena& GetThreadSafeArena(Arena& arena);

  template <typename T>
  using ImplTForTesting = typename T::Impl_;

  // Calls the private generated `InternalSwap` directly, bypassing the arena
  // checks in `Swap` and `UnsafeArenaSwap`.
  template <typename T>
  static void InternalSwapForTesting(T& lhs, T& rhs) {
    lhs.InternalSwap(&rhs);
  }

  // Returns the reflection payload of a `MapFieldBase`, or null if it does not
  // exist yet.
  template <typename MapFieldT>
  static auto* MapFieldMaybePayload(const MapFieldT& map_field) {
    return map_field.maybe_payload();
  }
};

}  // namespace internal
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_PRIVATE_ACCESS_H__
