// Protocol Buffers - Google's data interchange format
// Copyright 2022 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd
//
// Defines MessageTraits, a trait that provides access to the message prototype,
// class data, and the parse table. Specialized by codegen with hard-coded
// values to avoid runtime lookups.
//
// This file intentionally does not depend on protobuf_lite.

#ifndef GOOGLE_PROTOBUF_MESSAGE_TRAITS_H__
#define GOOGLE_PROTOBUF_MESSAGE_TRAITS_H__

#include <cstdint>
#include <type_traits>

#include "google/protobuf/private_access.h"

namespace google {
namespace protobuf {

class Message;
class MessageLite;

namespace internal {

struct MessageGlobalsBase;
struct ClassData;
struct ClassDataPrefix;

template <typename MessageT>
const ClassData* GetClassData(const MessageT& msg);

// Traits for messages.
// We use a class scope variable template, which can be specialized with a
// different type in a non-defining declaration.
// We need non-defining declarations because we might have duplicates of the
// same trait specification on each dependent coming from different .proto.h
// files.
struct MessageTraitsImpl {
  struct Undefined;
  // We use an incomplete type to cause a compiler error if something tries to
  // instantiate `value<T>` with a `T` that had no specialization.
  // The `enable_if` is there to workaround some compilers/tools that complain
  // on the declaration even with no instantiations.
  template <typename T>
  static std::enable_if_t<std::is_void_v<T>, Undefined> value;
};
template <typename T>
using MessageTraits = decltype(MessageTraitsImpl::value<std::remove_cv_t<T>>);

// Returns the ClassData for the given message. If the concrete message type is
// known, this returns a compile-time constant. Otherwise, `ClassData` is loaded
// from `MessageLite::GetClassData()`.
template <typename MessageT>
const ClassData* GetClassData(const MessageT& msg) {
  if constexpr (std::is_same_v<MessageT, MessageLite> ||
                std::is_same_v<MessageT, Message>) {
    return msg.GetClassData();
  } else {
    return MessageTraits<MessageT>::class_data();
  }
}

template <typename MessageT>
inline const ClassDataPrefix* PrivateAccess::GetClassDataPrefix(
    const MessageT& msg) {
  if constexpr (std::is_same_v<MessageT, MessageLite> ||
                std::is_same_v<MessageT, Message>) {
    return msg.GetClassDataPrefix();
  } else {
    return MessageTraits<MessageT>::class_data();
  }
}

// Compact integer tag identifying how a member field is destroyed inside
// `MessageLite::SharedDtorImpl`. Using integer tags keeps mangled names short
// and lets structurally identical destructors share one instantiation.
//
// Each destroyable field type registers in its own header by specializing:
//   - `kSharedDtorKind<T>` (maps field type `T` -> `SharedDtorKind`)
//   - `SharedDtorDestroy<kKind>(void*)` (destroys the field at the given
//     pointer).
enum class SharedDtorKind : uint8_t {
  kNone = 0,
  kArenaString,
  kInlinedString,
  kMicroString,
  kCord,
  kExtensionSet,
  kMessagePtr,
  kRepeatedField1,
  kRepeatedField4,
  kRepeatedField8,
  kRepeatedFieldCord,
  kRepeatedPtrMessage,
  kRepeatedPtrString,
  kMap,
  kMapField,
};

template <typename T>
inline constexpr SharedDtorKind kSharedDtorKind = SharedDtorKind::kNone;

template <SharedDtorKind kKind>
void SharedDtorDestroy(void* ptr) = delete;

}  // namespace internal
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_MESSAGE_TRAITS_H__
