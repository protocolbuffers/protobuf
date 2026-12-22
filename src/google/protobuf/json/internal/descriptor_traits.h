// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_JSON_INTERNAL_DESCRIPTOR_TRAITS_H__
#define GOOGLE_PROTOBUF_JSON_INTERNAL_DESCRIPTOR_TRAITS_H__

#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

#include "google/protobuf/type.pb.h"
#include "google/protobuf/wrappers.pb.h"
#include "google/protobuf/descriptor.pb.h"
#include "absl/algorithm/container.h"
#include "absl/container/flat_hash_map.h"
#include "absl/log/absl_log.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/strings/ascii.h"
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/json/internal/lexer.h"
#include "google/protobuf/json/internal/status_macros.h"
#include "google/protobuf/json/internal/untyped_message.h"
#include "google/protobuf/json_enumvalue_options.pb.h"


// Must be included last.
#include "google/protobuf/port_def.inc"

// Traits for working with descriptor.proto and type.proto generically.

namespace google {
namespace protobuf {
namespace json_internal {
enum class MessageType {
  kNotWellKnown,
  kAny,
  kWrapper,
  kStruct,
  kList,
  kValue,
  kNull,
  kTimestamp,
  kDuration,
  kFieldMask,
};

inline MessageType ClassifyMessage(absl::string_view name) {
  constexpr absl::string_view kWellKnownPkg = "google.protobuf.";
  if (!absl::StartsWith(name, kWellKnownPkg)) {
    return MessageType::kNotWellKnown;
  }
  name = name.substr(kWellKnownPkg.size());

  switch (name.size()) {
    case 3:
      if (name == "Any") {
        return MessageType::kAny;
      }
      break;
    case 5:
      if (name == "Value") {
        return MessageType::kValue;
      }
      break;
    case 6:
      if (name == "Struct") {
        return MessageType::kStruct;
      }
      break;
    case 8:
      if (name == "Duration") {
        return MessageType::kDuration;
      }
      break;
    case 9:
      if (name == "BoolValue") {
        return MessageType::kWrapper;
      }
      if (name == "NullValue") {
        return MessageType::kNull;
      }
      if (name == "ListValue") {
        return MessageType::kList;
      }
      if (name == "Timestamp") {
        return MessageType::kTimestamp;
      }
      if (name == "FieldMask") {
        return MessageType::kFieldMask;
      }
      break;
    case 10:
      if (name == "BytesValue" || name == "FloatValue" ||
          name == "Int32Value" || name == "Int64Value") {
        return MessageType::kWrapper;
      }
      break;
    case 11:
      if (name == "DoubleValue" || name == "StringValue" ||
          name == "UInt32Value" || name == "UInt64Value") {
        return MessageType::kWrapper;
      }
      break;
    default:
      break;
  }

  return MessageType::kNotWellKnown;
}

// Helper alias templates to avoid needing to write `typename` in function
// signatures.
template <typename Traits>
using Field = typename Traits::Field;
template <typename Traits>
using Desc = typename Traits::Desc;

// Traits for proto2-ish descriptors.
struct Proto2Descriptor {
  // A descriptor for introspecting the fields of a message type.
  //
  // Desc<Traits> needs to be handled through a const Desc& in most (but not
  // all, in the case of ResolverTraits) cases, so we do not include the const*
  // annotation on this type.
  using Desc = Descriptor;

  // A field descriptor for introspecting a single field.
  //
  // Field<Traits> is always copyable, so this can be a pointer directly.
  using Field = const FieldDescriptor*;

  /// Functions for working with descriptors. ///

  static absl::string_view TypeName(const Desc& d) { return d.full_name(); }

  static std::optional<Field> FieldByNumber(const Desc& d, int32_t number) {
    if (const auto* field = d.FindFieldByNumber(number)) {
      return field;
    }
    return std::nullopt;
  }

  static Field MustHaveField(const Desc& d, int32_t number,
                             JsonLocation::SourceLocation loc =
                                 JsonLocation::SourceLocation::current()) {
    auto f = FieldByNumber(d, number);
    if (!f.has_value()) {
      ABSL_LOG(FATAL)
          << absl::StrFormat(
                 "%s has, by definition, a field numbered %d, but it could not "
                 "be "
                 "looked up; this is a bug",
                 TypeName(d), number);
    }
    return *f;
  }

  static std::optional<Field> FieldByName(const Desc& d,
                                          absl::string_view name) {
    if (const auto* field = d.FindFieldByCamelcaseName(name)) {
      return field;
    }

    if (const auto* field = d.FindFieldByName(name)) {
      return field;
    }

    for (int i = 0; i < d.field_count(); ++i) {
      const auto* field = d.field(i);
      if (field->json_name() == name) {
        return field;
      }
    }

    return std::nullopt;
  }

  static Field KeyField(const Desc& d) { return d.map_key(); }

  static Field ValueField(const Desc& d) { return d.map_value(); }

  // Matches the preconditions of Descriptor::map_key() and map_value(), plus
  // field numbers 1 and 2 per the map_entry layout (also enforced by
  // DescriptorBuilder::ValidateMapEntry).
  static bool IsMapEntry(const Desc& d) {
    return d.options().map_entry() && d.field_count() == 2 &&
           d.field(0)->number() == 1 && d.field(1)->number() == 2;
  }

  static size_t FieldCount(const Desc& d) { return d.field_count(); }

  static Field FieldByIndex(const Desc& d, size_t idx) { return d.field(idx); }

  static std::optional<Field> ExtensionByName(const Desc& d,
                                              absl::string_view name) {
    auto* field = d.file()->pool()->FindExtensionByName(name);
    if (field == nullptr) {
      return std::nullopt;
    }
    return field;
  }

  /// Functions for introspecting fields. ///

  static absl::string_view FieldName(Field f) { return f->name(); }
  static absl::string_view FieldJsonName(Field f) { return f->json_name(); }
  static absl::string_view FieldFullName(Field f) { return f->full_name(); }

  static absl::string_view FieldTypeName(Field f) {
    if (f->type() == FieldDescriptor::TYPE_MESSAGE) {
      return f->message_type()->full_name();
    }
    if (f->type() == FieldDescriptor::TYPE_ENUM) {
      return f->enum_type()->full_name();
    }
    return "";
  }

  static FieldDescriptor::Type FieldType(Field f) { return f->type(); }

  static int32_t FieldNumber(Field f) { return f->number(); }

  static bool Is32Bit(Field f) {
    switch (f->cpp_type()) {
      case FieldDescriptor::CPPTYPE_UINT32:
      case FieldDescriptor::CPPTYPE_INT32:
      case FieldDescriptor::CPPTYPE_ENUM:
      case FieldDescriptor::CPPTYPE_FLOAT:
        return true;
      default:
        return false;
    }
  }

  static const Desc& ContainingType(Field f) { return *f->containing_type(); }

  static bool IsMap(Field f) { return f->is_map(); }

  static bool IsRepeated(Field f) { return f->is_repeated(); }

  static bool IsExplicitPresence(Field f) { return f->has_presence(); }

  static bool IsImplicitPresence(Field f) {
    return !f->is_repeated() && !f->has_presence();
  }

  static bool IsExtension(Field f) { return f->is_extension(); }

  static bool IsOneof(Field f) { return f->containing_oneof() != nullptr; }

  static absl::StatusOr<int32_t> EnumNumberByName(Field f,
                                                  absl::string_view name,
                                                  bool case_insensitive) {
    if (const EnumValueDescriptor* ev = f->enum_type()->FindValueByName(name)) {
      return ev->number();
    }

    if (case_insensitive) {
      // Under case-insensitive mode, we generate a map containing all valid
      // lower-case strings of the enum field.
      const absl::flat_hash_map<std::string, int32_t>& alternate_names =
          DescriptorPool::MemoizeProjection(
              f->enum_type(), [](const EnumDescriptor* e) {
                return MakeEnumJsonNameMapCaseless(e);
              });
      // Similarly, we need to perform a lookup with the enum string transformed
      // to lower-case.
      auto it = alternate_names.find(absl::AsciiStrToLower(name));
      if (it != alternate_names.end()) {
        return it->second;
      }
    } else {
      const absl::flat_hash_map<std::string, int32_t>& alternate_names =
          DescriptorPool::MemoizeProjection(
              f->enum_type(),
              [](const EnumDescriptor* e) { return MakeEnumJsonNameMap(e); });
      auto it = alternate_names.find(name);
      if (it != alternate_names.end()) {
        return it->second;
      }
    }
    return absl::InvalidArgumentError(
        absl::StrFormat("unknown enum value: '%s'", name));
  }

  static absl::StatusOr<std::string> EnumNameByNumber(Field f, int32_t number) {
    if (const auto* ev = f->enum_type()->FindValueByNumber(number)) {
      if (std::optional<absl::string_view> custom_name = CustomEnumJsonName(ev);
          custom_name.has_value()) {
        return std::string(*custom_name);
      }
      return std::string(ev->name());
    }
    return absl::InvalidArgumentError(
        absl::StrFormat("unknown enum number: '%d'", number));
  }

  // Looks up the corresponding Desc for `f`'s type, if there is one, and
  // calls `body` with it.
  //
  // This needs to have this funny callback API since whether or not the
  // Descriptor equivalent is an owning type depends on the trait.
  template <typename F>
  static absl::Status WithFieldType(Field f, F body) {
    return body(*f->message_type());
  }

  static absl::StatusOr<const Desc*> FindDynamicType(
      const Desc& desc, absl::string_view type_url) {
    size_t slash = type_url.rfind('/');
    if (slash == absl::string_view::npos || slash == 0) {
      return MakeInvalidTypeUrlError(type_url);
    }
    absl::string_view type_name = type_url.substr(slash + 1);

    const Descriptor* dyn_desc =
        desc.file()->pool()->FindMessageTypeByName(type_name);
    if (dyn_desc == nullptr) {
      return MakeUnknownTypeUrlError(type_url);
    }

    return dyn_desc;
  }

  // Like WithFieldType, but using dynamic lookup by type URL.
  template <typename F>
  static absl::Status WithDynamicType(const Desc& desc,
                                      absl::string_view type_url, F body) {
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(dyn_desc,
                                      FindDynamicType(desc, type_url));
    return body(*dyn_desc);
  }

 private:
  PROTOBUF_NOINLINE static absl::Status MakeInvalidTypeUrlError(
      absl::string_view type_url) {
    return absl::InvalidArgumentError(absl::StrCat(
        "@type must contain at least one / and a nonempty host; got: ",
        type_url));
  }

  PROTOBUF_NOINLINE static absl::Status MakeUnknownTypeUrlError(
      absl::string_view type_url) {
    return absl::InvalidArgumentError(
        absl::StrFormat("could not find @type '%s'", type_url));
  }
  // Returns the custom JSON name configured via `(pb.enumvalue.json).string`
  // on `ev`, or `std::nullopt` if unset. The returned view borrows from
  // `ev->options()` and remains valid for `ev`'s lifetime.
  static std::optional<absl::string_view> CustomEnumJsonName(
      const EnumValueDescriptor* ev) {
    const EnumValueOptions& options = ev->options();
    if (&options == &EnumValueOptions::default_instance() ||
        !options.HasExtension(pb::enumvalue::json)) {
      return std::nullopt;
    }
    const pb::enumvalue::JsonEnumValueOptions& opts =
        options.GetExtension(pb::enumvalue::json);
    if (!opts.has_string()) {
      return std::nullopt;
    }
    return opts.string();
  }

  static absl::flat_hash_map<std::string, int32_t> MakeEnumJsonNameMap(
      const EnumDescriptor* e) {
    absl::flat_hash_map<std::string, int32_t> alternate_names;

    for (int i = 0; i < e->value_count(); ++i) {
      const EnumValueDescriptor* ev = e->value(i);
      if (std::optional<absl::string_view> custom_name = CustomEnumJsonName(ev);
          custom_name.has_value()) {
        alternate_names[*custom_name] = ev->number();
      }
    }

    return alternate_names;
  }

  static absl::flat_hash_map<std::string, int32_t> MakeEnumJsonNameMapCaseless(
      const EnumDescriptor* e) {
    absl::flat_hash_map<std::string, int32_t> alternate_names;

    for (int i = 0; i < e->value_count(); ++i) {
      const EnumValueDescriptor* ev = e->value(i);
      if (std::optional<absl::string_view> custom_name = CustomEnumJsonName(ev);
          custom_name.has_value()) {
        alternate_names[absl::AsciiStrToLower(*custom_name)] = ev->number();
      }
      alternate_names[absl::AsciiStrToLower(ev->name())] = ev->number();
    }

    return alternate_names;
  }
};

// Traits for proto3-ish deserialization.
//
// See Proto2Descriptor for API docs.
struct Proto3Type {
  using Desc = ResolverPool::Message;
  using Field = const ResolverPool::Field*;

  /// Functions for working with descriptors. ///
  static absl::string_view TypeName(const Desc& d) { return d.proto().name(); }

  static std::optional<Field> FieldByNumber(const Desc& d, int32_t number) {
    const auto* f = d.FindField(number);
    return f == nullptr ? std::nullopt : std::make_optional(f);
  }

  static Field MustHaveField(const Desc& d, int32_t number,
                             JsonLocation::SourceLocation loc =
                                 JsonLocation::SourceLocation::current()) {
    auto f = FieldByNumber(d, number);
    if (!f.has_value()) {
      ABSL_LOG(FATAL)
          << absl::StrFormat(
                 "%s has, by definition, a field numbered %d, but it could not "
                 "be "
                 "looked up; this is a bug",
                 TypeName(d), number);
    }
    return *f;
  }

  static std::optional<Field> FieldByName(const Desc& d,
                                          absl::string_view name) {
    const auto* f = d.FindField(name);
    return f == nullptr ? std::nullopt : std::make_optional(f);
  }

  static Field KeyField(const Desc& d) { return &d.FieldsByIndex()[0]; }

  static Field ValueField(const Desc& d) { return &d.FieldsByIndex()[1]; }

  // Only check the 2-field (1, 2) layout expected by KeyField/ValueField rather
  // than full map_entry spec rules: type.proto is discouraged as a schema
  // format (see type.proto) and runtime schemas are treated as trusted input
  // (see SECURITY.md).
  static bool IsMapEntry(const Desc& d) {
    return d.proto().fields_size() == 2 && d.proto().fields(0).number() == 1 &&
           d.proto().fields(1).number() == 2;
  }

  static size_t FieldCount(const Desc& d) { return d.proto().fields_size(); }

  static Field FieldByIndex(const Desc& d, size_t idx) {
    return &d.FieldsByIndex()[idx];
  }

  static std::optional<Field> ExtensionByName(const Desc& d,
                                              absl::string_view name) {
    // type.proto cannot represent extensions, so this function always
    // fails.
    return std::nullopt;
  }

  /// Functions for introspecting fields. ///

  static absl::string_view FieldName(Field f) { return f->proto().name(); }
  static absl::string_view FieldJsonName(Field f) {
    return f->proto().json_name();
  }
  static absl::string_view FieldFullName(Field f) { return f->proto().name(); }

  static absl::string_view FieldTypeName(Field f) {
    absl::string_view url = f->proto().type_url();

    // If there is no slash, `slash` is string_view::npos, which is guaranteed
    // to be -1.
    size_t slash = url.rfind('/');
    return url.substr(slash + 1);
  }

  static FieldDescriptor::Type FieldType(Field f) {
    // The descriptor.proto and type.proto field type enums are required to be
    // the same, so we leverage this.
    return static_cast<FieldDescriptor::Type>(f->proto().kind());
  }

  static int32_t FieldNumber(Field f) { return f->proto().number(); }

  static bool Is32Bit(Field f) {
    switch (f->proto().kind()) {
      case google::protobuf::Field::TYPE_INT32:
      case google::protobuf::Field::TYPE_SINT32:
      case google::protobuf::Field::TYPE_UINT32:
      case google::protobuf::Field::TYPE_FIXED32:
      case google::protobuf::Field::TYPE_SFIXED32:
      case google::protobuf::Field::TYPE_FLOAT:
        return true;
      default:
        return false;
    }
  }

  static const Desc& ContainingType(Field f) { return f->parent(); }
  static bool IsMap(Field f) {
    if (f->proto().kind() != google::protobuf::Field::TYPE_MESSAGE) {
      return false;
    }
    if (!IsRepeated(f)) {
      return false;
    }

    bool value = false;
    (void)WithFieldType(f, [&value](const Desc& desc) {
      value = absl::c_any_of(desc.proto().options(), [&](auto& option) {
        if (option.name() != "map_entry") {
          return false;
        }
        google::protobuf::BoolValue map_entry;
        return option.value().UnpackTo(&map_entry) && map_entry.value();
      });
      return absl::OkStatus();
    });
    return value;
  }

  static bool IsRepeated(Field f) {
    return f->proto().cardinality() ==
           google::protobuf::Field::CARDINALITY_REPEATED;
  }

  static bool IsExplicitPresence(Field f) {
    // Implicit presence requires this weird check: in proto3 the following
    // cases support presence:
    // 1) Anything contained in a oneof (including things explicitly declared
    //    'optional' which are represented as as synthetic oneof in proto3).
    // 2) Fields that are a message type (but not map fields which are also
    //    TYPE_MESSAGE here).
    if (f->parent().proto().syntax() == google::protobuf::SYNTAX_PROTO3) {
      return f->proto().oneof_index() != 0 ||
             (f->proto().kind() == google::protobuf::Field::TYPE_MESSAGE &&
              !IsRepeated(f));
    }

    return f->proto().cardinality() ==
               google::protobuf::Field::CARDINALITY_OPTIONAL ||
           google::protobuf::Field::CARDINALITY_REQUIRED;
  }

  static bool IsImplicitPresence(Field f) {
    return !IsRepeated(f) && !IsExplicitPresence(f);
  }

  static bool IsExtension(Field f) { return false; }

  static bool IsOneof(Field f) { return f->proto().oneof_index() != 0; }

  static absl::StatusOr<int32_t> EnumNumberByName(Field f,
                                                  absl::string_view name,
                                                  bool case_insensitive) {
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(e, f->EnumType());

    for (const auto& ev : (*e).proto().enumvalue()) {
      if (case_insensitive) {
        // Two ifs to avoid doing operator== twice if the names are not equal.
        if (absl::EqualsIgnoreCase(ev.name(), name)) {
          return ev.number();
        }
      } else if (ev.name() == name) {
        return ev.number();
      }
    }
    return absl::InvalidArgumentError(
        absl::StrFormat("unknown enum value: '%s'", name));
  }

  static absl::StatusOr<std::string> EnumNameByNumber(Field f, int32_t number) {
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(e, f->EnumType());

    for (const auto& ev : (*e).proto().enumvalue()) {
      if (ev.number() == number) {
        return ev.name();
      }
    }
    return absl::InvalidArgumentError(
        absl::StrFormat("unknown enum number: '%d'", number));
  }

  template <typename F>
  static absl::Status WithFieldType(Field f, F body) {
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(m, f->MessageType());
    return body(*m);
  }

  static absl::StatusOr<const Desc*> FindDynamicType(
      const Desc& desc, absl::string_view type_url) {
    return desc.pool()->FindMessage(type_url);
  }

  template <typename F>
  static absl::Status WithDynamicType(const Desc& desc,
                                      absl::string_view type_url, F body) {
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(dyn_desc,
                                      FindDynamicType(desc, type_url));
    return body(*dyn_desc);
  }
};
}  // namespace json_internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
#endif  // GOOGLE_PROTOBUF_JSON_INTERNAL_DESCRIPTOR_TRAITS_H__
