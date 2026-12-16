// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/json/internal/parser.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "google/protobuf/type.pb.h"
#include "absl/base/optimization.h"
#include "absl/container/flat_hash_set.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/strings/ascii.h"
#include "absl/strings/escaping.h"
#include "absl/strings/match.h"
#include "absl/strings/numbers.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/io/zero_copy_sink.h"
#include "google/protobuf/io/zero_copy_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/json/internal/descriptor_traits.h"
#include "google/protobuf/json/internal/lexer.h"
#include "google/protobuf/json/internal/message_path.h"
#include "google/protobuf/json/internal/param_traits.h"
#include "google/protobuf/json/internal/parser_traits.h"
#include "google/protobuf/json/internal/status_macros.h"
#include "google/protobuf/json/internal/untyped_message.h"
#include "google/protobuf/json/internal/zero_copy_buffered_stream.h"
#include "google/protobuf/message.h"
#include "google/protobuf/port.h"
#include "google/protobuf/util/type_resolver.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace json_internal {
namespace {
// This file contains code that drives a JsonLexer to visit a JSON document and
// convert it into some form of proto.
//
// This semantic layer is duplicated: proto2-ish code can deserialize directly
// into a message, whereas proto3-ish code deserializes into a byte stream,
// using TypeResolvers instead of Descriptors.
//
// The parsing code is templated over which of these two reflection + output
// combinations is used. The traits types that collect the per-instantiation
// functionality can be found in json_util2_parser_traits-inl.h.

// This table maps an unsigned `char` value, interpreted as an ASCII character,
// to a corresponding value in the base64 alphabet (both traditional and
// "web-safe" characters are included).
//
// If a character is not valid base64, it maps to -1; this is used by the bit
// operations that assemble a base64-encoded word to determine if an error
// occurred, by checking the sign bit.
constexpr signed char kBase64Table[256] = {
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       62 /*+*/, -1,       62 /*-*/, -1,       63 /*/ */, 52 /*0*/,
    53 /*1*/, 54 /*2*/, 55 /*3*/, 56 /*4*/, 57 /*5*/, 58 /*6*/,  59 /*7*/,
    60 /*8*/, 61 /*9*/, -1,       -1,       -1,       -1,        -1,
    -1,       -1,       0 /*A*/,  1 /*B*/,  2 /*C*/,  3 /*D*/,   4 /*E*/,
    5 /*F*/,  6 /*G*/,  07 /*H*/, 8 /*I*/,  9 /*J*/,  10 /*K*/,  11 /*L*/,
    12 /*M*/, 13 /*N*/, 14 /*O*/, 15 /*P*/, 16 /*Q*/, 17 /*R*/,  18 /*S*/,
    19 /*T*/, 20 /*U*/, 21 /*V*/, 22 /*W*/, 23 /*X*/, 24 /*Y*/,  25 /*Z*/,
    -1,       -1,       -1,       -1,       63 /*_*/, -1,        26 /*a*/,
    27 /*b*/, 28 /*c*/, 29 /*d*/, 30 /*e*/, 31 /*f*/, 32 /*g*/,  33 /*h*/,
    34 /*i*/, 35 /*j*/, 36 /*k*/, 37 /*l*/, 38 /*m*/, 39 /*n*/,  40 /*o*/,
    41 /*p*/, 42 /*q*/, 43 /*r*/, 44 /*s*/, 45 /*t*/, 46 /*u*/,  47 /*v*/,
    48 /*w*/, 49 /*x*/, 50 /*y*/, 51 /*z*/, -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1,       -1,       -1,        -1,
    -1,       -1,       -1,       -1};

uint32_t Base64Lookup(char c) {
  // Sign-extend return value so high bit will be set on any unexpected char.
  return static_cast<uint32_t>(kBase64Table[static_cast<uint8_t>(c)]);
}

// Decodes `base64` in-place, shrinking the length as appropriate.
absl::StatusOr<absl::Span<char>> DecodeBase64InPlace(absl::Span<char> base64) {
  // We decode in place. This is safe because this is a new buffer (not
  // aliasing the input) and because base64 decoding shrinks 4 bytes into 3.
  char* out = base64.data();
  const char* ptr = base64.data();
  const char* end = ptr + base64.size();
  const char* end4 = ptr + (base64.size() & ~3u);

  for (; ptr < end4; ptr += 4, out += 3) {
    auto val = Base64Lookup(ptr[0]) << 18 | Base64Lookup(ptr[1]) << 12 |
               Base64Lookup(ptr[2]) << 6 | Base64Lookup(ptr[3]) << 0;

    if (static_cast<int32_t>(val) < 0) {
      // Junk chars or padding. Remove trailing padding, if any.
      if (end - ptr == 4 && ptr[3] == '=') {
        if (ptr[2] == '=') {
          end -= 2;
        } else {
          end -= 1;
        }
      }
      break;
    }

    out[0] = val >> 16;
    out[1] = (val >> 8) & 0xff;
    out[2] = val & 0xff;
  }

  if (ptr < end) {
    uint32_t val = ~0u;
    switch (end - ptr) {
      case 2:
        val = Base64Lookup(ptr[0]) << 18 | Base64Lookup(ptr[1]) << 12;
        out[0] = val >> 16;
        out += 1;
        break;
      case 3:
        val = Base64Lookup(ptr[0]) << 18 | Base64Lookup(ptr[1]) << 12 |
              Base64Lookup(ptr[2]) << 6;
        out[0] = val >> 16;
        out[1] = (val >> 8) & 0xff;
        out += 2;
        break;
    }

    if (static_cast<int32_t>(val) < 0) {
      return absl::InvalidArgumentError("corrupt base64");
    }
  }

  return absl::MakeSpan(base64).first(static_cast<size_t>(out - base64.data()));
}

template <typename T>
static absl::Status ParseFloatStringAsInt(
    const LocationWith<MaybeOwnedString>& x, T* out, double lo, double hi) {
  double d;
  if (!absl::SimpleAtod(x.value.AsView(), &d) || !std::isfinite(d)) {
    return x.loc.Invalid(
        absl::StrFormat("invalid number: '%s'", x.value.AsView()));
  }

  // Conversion overflow here would be UB.
  if (lo > d || d > hi) {
    return x.loc.Invalid("JSON number out of range for int");
  }
  *out = static_cast<T>(d);
  if (d - static_cast<double>(*out) != 0) {
    return x.loc.Invalid(
        "expected integer, but JSON number had fractional part");
  }

  return absl::OkStatus();
}

template <typename T>
absl::StatusOr<LocationWith<T>> ParseIntInner(JsonLexer& lex, double lo,
                                              double hi) {
  PB_JSON_INTERNAL_DEFINE_OR_RETURN(kind, lex.PeekKind());

  LocationWith<T> n;
  switch (kind) {
    case JsonLexer::kNum: {
      absl::StatusOr<LocationWith<MaybeOwnedString>> x = lex.ParseRawNumber();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(x);
      n.loc = x->loc;
      if (absl::SimpleAtoi(x->value.AsView(), &n.value)) {
        break;
      }

      PB_JSON_INTERNAL_RETURN_IF_ERROR(
          ParseFloatStringAsInt<T>(*x, &n.value, lo, hi));
      break;
    }
    case JsonLexer::kStr: {
      absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

      n.loc = str->loc;

      // SimpleAtoi will ignore leading and trailing whitespace, so we need
      // to check for it ourselves.
      for (char c : str->value.AsView()) {
        if (absl::ascii_isspace(c)) {
          return lex.Invalid("non-number characters in quoted number");
        }
      }
      if (absl::SimpleAtoi(str->value.AsView(), &n.value)) {
        break;
      }

      PB_JSON_INTERNAL_RETURN_IF_ERROR(
          ParseFloatStringAsInt<T>(*str, &n.value, lo, hi));
      break;
    }
    default:
      return lex.Invalid("expected number or string");
  }

  return n;
}

template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseInt(JsonLexer& lex, Field<Traits> field,
                                        GoodParam<Set> set) {
  absl::StatusOr<LocationWith<int64_t>> n =
      ParseIntInner<int64_t>(lex, -9007199254740992.0, 9007199254740992.0);
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(n);

  if (Traits::Is32Bit(field)) {
    if (std::numeric_limits<int32_t>::min() > n->value ||
        n->value > std::numeric_limits<int32_t>::max()) {
      return n->loc.Invalid("integer out of range");
    }
  }

  set(field, n->value);
  return absl::OkStatus();
}

template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseUInt(JsonLexer& lex, Field<Traits> field,
                                         GoodParam<Set> set) {
  absl::StatusOr<LocationWith<uint64_t>> n =
      ParseIntInner<uint64_t>(lex, 0, 18014398509481984.0);
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(n);

  if (Traits::Is32Bit(field)) {
    if (n->value > std::numeric_limits<uint32_t>::max()) {
      return n->loc.Invalid("integer out of range");
    }
  }

  set(field, n->value);
  return absl::OkStatus();
}

template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseFp(JsonLexer& lex, Field<Traits> field,
                                       GoodParam<Set> set) {
  PB_JSON_INTERNAL_DEFINE_OR_RETURN(kind, lex.PeekKind());

  double n;
  switch (kind) {
    case JsonLexer::kNum: {
      absl::StatusOr<LocationWith<double>> d = lex.ParseNumber();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(d);
      n = d->value;
      break;
    }
    case JsonLexer::kStr: {
      absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

      if (str->value == "NaN") {
        n = NAN;
      } else if (str->value == "Infinity") {
        n = INFINITY;
      } else if (str->value == "-Infinity") {
        n = -INFINITY;
      } else if (!absl::SimpleAtod(str->value.AsView(), &n)) {
        return str->loc.Invalid("non-number characters in quoted number");
      }
      break;
    }
    default:
      return lex.Invalid("expected number or string");
  }

  if (Traits::Is32Bit(field)) {
    // Detect out-of-range 32-bit floats by seeing whether the conversion result
    // is still finite. Finite extreme values may have textual representations
    // that parse to 64-bit values outside the 32-bit range, but which are
    // closer to the 32-bit extreme than to the "next value with the same
    // precision".
    if (std::isfinite(n) && !std::isfinite(static_cast<float>(n))) {
      return lex.Invalid("float out of range");
    }
  }

  set(field, n);
  return absl::OkStatus();
}

template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseBool(JsonLexer& lex, Field<Traits> field,
                                         GoodParam<Set> set) {
  PB_JSON_INTERNAL_DEFINE_OR_RETURN(kind, lex.PeekKind());

  switch (kind) {
    case JsonLexer::kTrue:
      PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect("true"));
      set(field, true);
      break;
    case JsonLexer::kFalse:
      PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect("false"));
      set(field, false);
      break;
    case JsonLexer::kStr: {
      if (!lex.options().allow_legacy_nonconformant_behavior) {
        goto bad;
      }

      auto x = lex.ParseUtf8();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(x);

      bool flag;
      if (!absl::SimpleAtob(x->value, &flag)) {
        // Is this error a lie? Do we accept things other than "true" and
        // "false" because SimpleAtob does? Absolutely!
        return x->loc.Invalid("expected 'true' or 'false'");
      }
      set(field, flag);

      break;
    }
    bad:
    default:
      return lex.Invalid("expected 'true' or 'false'");
  }

  return absl::OkStatus();
}

template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseStrOrBytes(JsonLexer& lex,
                                               Field<Traits> field,
                                               GoodParam<Set> set) {
  absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

  if (Traits::FieldType(field) == FieldDescriptor::TYPE_BYTES) {
    std::string& b64 = str->value.ToString();
    absl::StatusOr<absl::Span<char>> decoded =
        DecodeBase64InPlace(absl::MakeSpan(&b64[0], b64.size()));
    if (!decoded.ok()) {
      return str->loc.Invalid(decoded.status().message());
    }
    b64.resize(decoded->size());
  }

  set(field, str->value.AsView());
  return absl::OkStatus();
}

template <typename Traits>
absl::StatusOr<std::optional<int32_t>> ParseEnumFromStr(
    const json_internal::ParseOptions& options, MaybeOwnedString& str,
    Field<Traits> field) {
  absl::StatusOr<int32_t> value = Traits::EnumNumberByName(
      field, str.AsView(), options.case_insensitive_enum_parsing);
  if (value.ok()) {
    return std::optional<int32_t>(*value);
  }

  int32_t i;
  if (absl::SimpleAtoi(str.AsView(), &i)) {
    return std::optional<int32_t>(i);
  } else if (options.ignore_unknown_fields) {
    return {std::nullopt};
  }

  return value.status();
}

// Parses an enum; can return nullopt if a quoted enumerator that we don't
// know about is received and `ignore_unknown_fields` is set.
template <typename Traits, typename Set>
PROTOBUF_NOINLINE absl::Status ParseEnum(JsonLexer& lex, Field<Traits> field,
                                         GoodParam<Set> set) {
  PB_JSON_INTERNAL_DEFINE_OR_RETURN(kind, lex.PeekKind());

  int32_t n = 0;
  switch (kind) {
    case JsonLexer::kStr: {
      absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

      auto e = ParseEnumFromStr<Traits>(lex.options(), str->value, field);
      PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(e);
      if (!e->has_value()) {
        set(field, std::nullopt);
        return absl::OkStatus();
      }
      n = **e;
      break;
    }
    case JsonLexer::kNum:
      return ParseInt<Traits>(lex, field, set);
    default:
      return lex.Invalid("expected number or string");
  }

  set(field, n);
  return absl::OkStatus();
}

// Mutually recursive with functions that follow.
template <typename Traits>
absl::Status ParseMessage(JsonLexer& lex, const Desc<Traits>& desc,
                          Msg<Traits>& msg, bool any_reparse);

PROTOBUF_NOINLINE absl::Status UnsupportedFieldType(
    JsonLexer& lex, FieldDescriptor::Type type,
    JsonLexer::SourceLocation sl = JsonLexer::SourceLocation::current()) {
  return lex.Invalid(absl::StrCat("unsupported field type: ", type), sl);
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseSingular(JsonLexer& lex,
                                             Field<Traits> field,
                                             Msg<Traits>& msg) {
  auto field_type = Traits::FieldType(field);
  if (lex.Peek(JsonLexer::kNull)) {
    auto message_type = ClassifyMessage(Traits::FieldTypeName(field));

    if (message_type == MessageType::kNull) {
      Traits::SetEnum(field, msg, 0);
    } else if (message_type == MessageType::kValue) {
      return Traits::NewMsg(
          field, msg,
          [&](const Desc<Traits>& type, Msg<Traits>& msg) -> absl::Status {
            auto field = Traits::FieldByNumber(type, 1);
            ABSL_DCHECK(field.has_value());
            PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect("null"));
            Traits::SetEnum(Traits::MustHaveField(type, 1), msg, 0);
            return absl::OkStatus();
          });
    }
    return lex.Expect("null");
  }

  switch (field_type) {
    case FieldDescriptor::TYPE_FLOAT:
      return ParseFp<Traits>(lex, field, [&msg](auto f, double v) {
        Traits::SetFloat(f, msg, static_cast<float>(v));
      });
    case FieldDescriptor::TYPE_DOUBLE:
      return ParseFp<Traits>(lex, field, [&msg](auto f, double v) {
        Traits::SetDouble(f, msg, v);
      });

    case FieldDescriptor::TYPE_SFIXED64:
    case FieldDescriptor::TYPE_SINT64:
    case FieldDescriptor::TYPE_INT64:
      return ParseInt<Traits>(lex, field, [&msg](auto f, int64_t v) {
        Traits::SetInt64(f, msg, v);
      });
    case FieldDescriptor::TYPE_FIXED64:
    case FieldDescriptor::TYPE_UINT64:
      return ParseUInt<Traits>(lex, field, [&msg](auto f, uint64_t v) {
        Traits::SetUInt64(f, msg, v);
      });

    case FieldDescriptor::TYPE_SFIXED32:
    case FieldDescriptor::TYPE_SINT32:
    case FieldDescriptor::TYPE_INT32:
      return ParseInt<Traits>(lex, field, [&msg](auto f, int64_t v) {
        Traits::SetInt32(f, msg, static_cast<int32_t>(v));
      });
    case FieldDescriptor::TYPE_FIXED32:
    case FieldDescriptor::TYPE_UINT32:
      return ParseUInt<Traits>(lex, field, [&msg](auto f, uint64_t v) {
        Traits::SetUInt32(f, msg, static_cast<uint32_t>(v));
      });
    case FieldDescriptor::TYPE_BOOL:
      return ParseBool<Traits>(
          lex, field, [&msg](auto f, bool v) { Traits::SetBool(f, msg, v); });
    case FieldDescriptor::TYPE_STRING:
    case FieldDescriptor::TYPE_BYTES:
      return ParseStrOrBytes<Traits>(lex, field,
                                     [&msg](auto f, absl::string_view v) {
                                       Traits::SetString(f, msg, v);
                                     });
    case FieldDescriptor::TYPE_ENUM:
      return ParseEnum<Traits>(
          lex, field, [&msg](auto f, std::optional<int32_t> v) {
            if (v.has_value() || Traits::IsImplicitPresence(f)) {
              Traits::SetEnum(f, msg, v.value_or(0));
            }
          });
    case FieldDescriptor::TYPE_MESSAGE:
    case FieldDescriptor::TYPE_GROUP:
      return Traits::NewMsg(
          field, msg,
          [&](const Desc<Traits>& type, Msg<Traits>& msg) -> absl::Status {
            return ParseMessage<Traits>(lex, type, msg,
                                        /*any_reparse=*/false);
          });
    default:
      return UnsupportedFieldType(lex, Traits::FieldType(field));
  }

  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status EmitNull(JsonLexer& lex, Field<Traits> field,
                                        Msg<Traits>& msg) {
  PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect("null"));
  switch (Traits::FieldType(field)) {
    case FieldDescriptor::TYPE_FLOAT:
      Traits::SetFloat(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_DOUBLE:
      Traits::SetDouble(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_SFIXED64:
    case FieldDescriptor::TYPE_SINT64:
    case FieldDescriptor::TYPE_INT64:
      Traits::SetInt64(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_FIXED64:
    case FieldDescriptor::TYPE_UINT64:
      Traits::SetUInt64(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_SFIXED32:
    case FieldDescriptor::TYPE_SINT32:
    case FieldDescriptor::TYPE_INT32:
      Traits::SetInt32(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_FIXED32:
    case FieldDescriptor::TYPE_UINT32:
      Traits::SetUInt32(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_BOOL:
      Traits::SetBool(field, msg, false);
      break;
    case FieldDescriptor::TYPE_STRING:
    case FieldDescriptor::TYPE_BYTES:
      Traits::SetString(field, msg, "");
      break;
    case FieldDescriptor::TYPE_ENUM:
      Traits::SetEnum(field, msg, 0);
      break;
    case FieldDescriptor::TYPE_MESSAGE:
    case FieldDescriptor::TYPE_GROUP:
      return Traits::NewMsg(field, msg,
                            [](const auto&, const auto&) -> absl::Status {
                              return absl::OkStatus();
                            });
    default:
      return lex.Invalid(
          absl::StrCat("unsupported field type: ", Traits::FieldType(field)));
  }
  return absl::OkStatus();
}

// Parses map key via key consumer 'consume_key' into the key field of the
// map entry message 'entry' of type 'type'.
template <typename Traits, typename ConsumeKey>
PROTOBUF_NOINLINE absl::Status ParseMapKey(const Desc<Traits>& type,
                                           Msg<Traits>& entry,
                                           GoodParam<ConsumeKey> consume_key) {
  return consume_key([&](LocationWith<MaybeOwnedString>& key) -> absl::Status {
    auto key_field = Traits::KeyField(type);
    switch (Traits::FieldType(key_field)) {
      case FieldDescriptor::TYPE_INT64:
      case FieldDescriptor::TYPE_SINT64:
      case FieldDescriptor::TYPE_SFIXED64: {
        int64_t n;
        if (!absl::SimpleAtoi(key.value.AsView(), &n)) {
          return key.loc.Invalid("non-number characters in quoted number");
        }
        Traits::SetInt64(key_field, entry, n);
        break;
      }
      case FieldDescriptor::TYPE_UINT64:
      case FieldDescriptor::TYPE_FIXED64: {
        uint64_t n;
        if (!absl::SimpleAtoi(key.value.AsView(), &n)) {
          return key.loc.Invalid("non-number characters in quoted number");
        }
        Traits::SetUInt64(key_field, entry, n);
        break;
      }
      case FieldDescriptor::TYPE_INT32:
      case FieldDescriptor::TYPE_SINT32:
      case FieldDescriptor::TYPE_SFIXED32: {
        int32_t n;
        if (!absl::SimpleAtoi(key.value.AsView(), &n)) {
          return key.loc.Invalid("non-number characters in quoted number");
        }
        Traits::SetInt32(key_field, entry, n);
        break;
      }
      case FieldDescriptor::TYPE_UINT32:
      case FieldDescriptor::TYPE_FIXED32: {
        uint32_t n;
        if (!absl::SimpleAtoi(key.value.AsView(), &n)) {
          return key.loc.Invalid("non-number characters in quoted number");
        }
        Traits::SetUInt32(key_field, entry, n);
        break;
      }
      case FieldDescriptor::TYPE_BOOL: {
        if (key.value == "true") {
          Traits::SetBool(key_field, entry, true);
        } else if (key.value == "false") {
          Traits::SetBool(key_field, entry, false);
        } else {
          return key.loc.Invalid(absl::StrFormat(
              "expected bool string, got '%s'", key.value.AsView()));
        }
        break;
      }
      case FieldDescriptor::TYPE_STRING: {
        Traits::SetString(key_field, entry, key.value.AsView());
        break;
      }
      default:
        return key.loc.Invalid("unsupported map key type");
    }
    return absl::OkStatus();
  });
}

template <typename Traits>
absl::Status ParseArray(JsonLexer& lex, Field<Traits> field, Msg<Traits>& msg) {
  if (lex.Peek(JsonLexer::kNull)) {
    return lex.Expect("null");
  }

  MessageType type = ClassifyMessage(Traits::FieldTypeName(field));
  // Note that this is sufficient to catch when we are inside of a ListValue,
  // because a ListValue's sole field is of type Value. Thus, we only need to
  // classify cases in which we are inside of an array and parsing messages
  // that like looking like arrays.
  //
  // This will also correctly handle e.g. writing out a ListValue with the
  // legacy syntax of `{"values": [[0], [1], [2]]}`, which does not go through
  // the custom parser handler.
  const bool can_flatten = lex.options().allow_legacy_nonconformant_behavior &&
                           type != MessageType::kValue &&
                           type != MessageType::kList;

  return lex.VisitArray([&]() -> absl::Status {
    lex.path().NextRepeated();

    if (lex.Peek(JsonLexer::kNull)) {
      if (type == MessageType::kValue || type == MessageType::kNull) {
        return ParseSingular<Traits>(lex, field, msg);
      }

      if (lex.options().allow_legacy_nonconformant_behavior) {
        return EmitNull<Traits>(lex, field, msg);
      }
      return lex.Invalid("null cannot occur inside of repeated fields");
    }

    if (can_flatten && lex.Peek(JsonLexer::kArr)) {
      // You read that right. In legacy mode, if we encounter an array within
      // an array, we just flatten it as part of the current array!
      //
      // This DOES NOT apply when parsing a google.protobuf.Value or a
      // google.protobuf.ListValue!
      return ParseArray<Traits>(lex, field, msg);
    }
    return ParseSingular<Traits>(lex, field, msg);
  });
}

// Parses one map entry for 'map_field' of type map<*, enum> in 'parent_msg'
// with key consumer 'consume_key'.
// The implementation is careful not to invoke Traits::NewMsg (which emits a new
// message) if the enum value is unknown but we can recover from it.
// This is tested by ParseMapWithEnumValuesProto{2,3}WithUnknownFields tests in
// kReflective codec mode.
template <typename Traits, typename ConsumeKey>
PROTOBUF_NOINLINE absl::Status ParseMapOfEnumsEntry(
    JsonLexer& lex, Field<Traits> map_field, Msg<Traits>& parent_msg,
    GoodParam<ConsumeKey> consume_key) {
  // Parse the key eagerly before ParseEnum.
  return consume_key([&](LocationWith<MaybeOwnedString>& key) -> absl::Status {
    // Parse the enum value from string, advancing the lexer.
    std::optional<int32_t> enum_value;
    PB_JSON_INTERNAL_RETURN_IF_ERROR(Traits::WithFieldType(
        map_field, [&lex, &enum_value](const Desc<Traits>& map_entry_desc) {
          return ParseEnum<Traits>(
              lex, Traits::ValueField(map_entry_desc),
              [&enum_value](auto, auto e) { enum_value = e; });
        }));

    if (enum_value.has_value()) {
      return Traits::NewMsg(
          map_field, parent_msg,
          [&key, value = *enum_value](const Desc<Traits>& type,
                                      Msg<Traits>& entry) -> absl::Status {
            PB_JSON_INTERNAL_RETURN_IF_ERROR(ParseMapKey<Traits>(
                type, entry, [&](auto cb) { return cb(key); }));
            Traits::SetEnum(Traits::ValueField(type), entry, value);
            return absl::OkStatus();
          });
    } else {
      // If we don't have enum value here, it means that it was OK to ignore it
      // due to ignore_unknown_fields flag, otherwise ParseEnum call would fail
      // above with "unknown enum value: " invalid argument error.
      ABSL_DCHECK(lex.options().ignore_unknown_fields);
      return absl::OkStatus();
    }
  });
}

// Parses one map entry for 'map_field' in 'parent_msg' with key consumer
// 'consume_key'.
template <typename Traits, typename ConsumeKey>
absl::Status ParseMapEntry(JsonLexer& lex, Field<Traits> map_field,
                           Msg<Traits>& parent_msg,
                           GoodParam<ConsumeKey> consume_key) {
  return Traits::NewMsg(
      map_field, parent_msg,
      [&](const Desc<Traits>& type, Msg<Traits>& entry) -> absl::Status {
        PB_JSON_INTERNAL_RETURN_IF_ERROR(
            ParseMapKey<Traits>(type, entry, consume_key));
        return ParseSingular<Traits>(lex, Traits::ValueField(type), entry);
      });
}

// Out of line to reduce stack usage of the happy path.
PROTOBUF_NOINLINE absl::Status MakeDuplicateKeyError(
    const LocationWith<MaybeOwnedString>& key) {
  return key.loc.Invalid(absl::StrFormat(
      "got unexpectedly-repeated repeated map key: '%s'", key.value.AsView()));
}

template <typename Traits, bool is_map_of_enums>
absl::Status ParseMapImpl(JsonLexer& lex, Field<Traits> field,
                          Msg<Traits>& msg) {
  absl::flat_hash_set<std::string> keys_seen;
  return lex.VisitObject([&](auto consume_key) -> absl::Status {
    const auto consume_unique_key = [&keys_seen,
                                     consume_key](auto cb) -> absl::Status {
      return consume_key(
          [&](LocationWith<MaybeOwnedString>& key) -> absl::Status {
            auto insert_result = keys_seen.emplace(key.value.AsView());
            if (ABSL_PREDICT_FALSE(!insert_result.second)) {
              return MakeDuplicateKeyError(key);
            }
            return cb(key);
          });
    };

    lex.path().NextRepeated();

    if constexpr (is_map_of_enums) {
      // Special case for map<*, enum> due to handling of unknown enum
      // values. See comments above ParseMapOfEnumsEntry for details.
      return ParseMapOfEnumsEntry<Traits>(lex, field, msg, consume_unique_key);
    } else {
      return ParseMapEntry<Traits>(lex, field, msg, consume_unique_key);
    }
  });
}

template <typename Traits>
absl::Status ParseMap(JsonLexer& lex, Field<Traits> field, Msg<Traits>& msg) {
  if (lex.Peek(JsonLexer::kNull)) {
    return lex.Expect("null");
  }

  bool is_map_of_enums = false;
  PB_JSON_INTERNAL_RETURN_IF_ERROR(Traits::WithFieldType(
      field, [&lex, &is_map_of_enums](const Desc<Traits>& desc) {
        if (!Traits::IsMapEntry(desc)) {
          return lex.Invalid("invalid map entry type");
        }
        is_map_of_enums = Traits::FieldType(Traits::ValueField(desc)) ==
                          FieldDescriptor::TYPE_ENUM;
        return absl::OkStatus();
      }));

  if (ABSL_PREDICT_FALSE(is_map_of_enums)) {
    return ParseMapImpl<Traits, true>(lex, field, msg);
  } else {
    return ParseMapImpl<Traits, false>(lex, field, msg);
  }
}

std::optional<uint32_t> TakeTimeDigitsWithSuffixAndAdvance(
    absl::string_view& data, int digits, absl::string_view end) {
  ABSL_DCHECK_LE(digits, 9);

  uint32_t val = 0;
  for (int i = 0; i < digits; ++i) {
    if (data.empty()) return std::nullopt;
    uint32_t digit = data[0] - '0';
    if (digit >= 10) return std::nullopt;

    val *= 10;
    val += digit;
    data = data.substr(1);
  }
  if (!absl::StartsWith(data, end)) {
    return std::nullopt;
  }

  data = data.substr(end.size());
  return val;
}

std::optional<int32_t> TakeNanosAndAdvance(absl::string_view& data) {
  int32_t frac_secs = 0;
  size_t frac_digits = 0;
  if (absl::StartsWith(data, ".")) {
    for (char c : data.substr(1)) {
      if (!absl::ascii_isdigit(c)) {
        break;
      }
      ++frac_digits;
    }
    auto digits = data.substr(1, frac_digits);
    if (frac_digits == 0 || frac_digits > 9 ||
        !absl::SimpleAtoi(digits, &frac_secs)) {
      return std::nullopt;
    }
    data = data.substr(frac_digits + 1);
  }
  for (int i = 0; i < 9 - frac_digits; ++i) {
    frac_secs *= 10;
  }
  return frac_secs;
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseTimestamp(JsonLexer& lex,
                                              const Desc<Traits>& desc,
                                              Msg<Traits>& msg) {
  if (lex.Peek(JsonLexer::kNull)) {
    return lex.Expect("null");
  }

  absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

  absl::string_view data = str->value.AsView();
  if (data.size() < 20) {
    return str->loc.Invalid("timestamp string too short");
  }

  int64_t secs;
  {
    /* 1972-01-01T01:00:00 */
    auto year = TakeTimeDigitsWithSuffixAndAdvance(data, 4, "-");
    if (!year.has_value() || *year == 0) {
      return str->loc.Invalid("bad year in timestamp");
    }
    auto mon = TakeTimeDigitsWithSuffixAndAdvance(data, 2, "-");
    if (!mon.has_value() || *mon == 0 || *mon > 12) {
      return str->loc.Invalid("bad month in timestamp");
    }
    auto day = TakeTimeDigitsWithSuffixAndAdvance(data, 2, "T");
    if (!day.has_value() || *day == 0) {
      return str->loc.Invalid("bad day in timestamp");
    }
    static constexpr uint32_t kDaysPerMonth[] = {0,  31, 28, 31, 30, 31, 30,
                                                 31, 31, 30, 31, 30, 31};
    uint32_t max_day = kDaysPerMonth[*mon];
    if (*mon == 2 &&
        (*year % 4 == 0 && (*year % 100 != 0 || *year % 400 == 0))) {
      ++max_day;
    }
    if (*day > max_day) {
      return str->loc.Invalid("bad day in timestamp");
    }
    auto hour = TakeTimeDigitsWithSuffixAndAdvance(data, 2, ":");
    if (!hour.has_value() || *hour > 23) {
      return str->loc.Invalid("bad hours in timestamp");
    }
    auto min = TakeTimeDigitsWithSuffixAndAdvance(data, 2, ":");
    if (!min.has_value() || *min > 59) {
      return str->loc.Invalid("bad minutes in timestamp");
    }
    auto sec = TakeTimeDigitsWithSuffixAndAdvance(data, 2, "");
    if (!sec.has_value() || *sec > 59) {
      return str->loc.Invalid("bad seconds in timestamp");
    }

    uint32_t m_adj = *mon - 3;  // March-based month.
    uint32_t carry = m_adj > *mon ? 1 : 0;

    uint32_t year_base = 4800;  // Before min year, multiple of 400.
    uint32_t y_adj = *year + year_base - carry;

    uint32_t month_days = ((m_adj + carry * 12) * 62719 + 769) / 2048;
    uint32_t leap_days = y_adj / 4 - y_adj / 100 + y_adj / 400;
    int32_t epoch_days =
        y_adj * 365 + leap_days + month_days + (*day - 1) - 2472632;

    secs = int64_t{epoch_days} * 86400 + *hour * 3600 + *min * 60 + *sec;
  }

  auto nanos = TakeNanosAndAdvance(data);
  if (!nanos.has_value()) {
    return str->loc.Invalid("timestamp had bad nanoseconds");
  }

  if (data.empty()) {
    return str->loc.Invalid("timestamp missing timezone offset");
  }

  {
    // [+-]hh:mm or Z
    bool neg = false;
    switch (data[0]) {
      case '-':
        neg = true;
        [[fallthrough]];
      case '+': {
        if (data.size() != 6) {
          return str->loc.Invalid("timestamp offset of wrong size.");
        }

        data = data.substr(1);
        auto hour = TakeTimeDigitsWithSuffixAndAdvance(data, 2, ":");
        auto mins = TakeTimeDigitsWithSuffixAndAdvance(data, 2, "");
        if (!hour.has_value() || *hour > 23 || !mins.has_value() ||
            *mins > 59) {
          return str->loc.Invalid("timestamp offset has bad hours and minutes");
        }

        int64_t offset = (*hour * 60 + *mins) * 60;
        secs += (neg ? offset : -offset);
        break;
      }
      // Lowercase z is not accepted, per the spec.
      case 'Z':
        if (data.size() == 1) {
          break;
        }
        [[fallthrough]];
      default:
        return str->loc.Invalid("bad timezone offset");
    }
  }

  constexpr int64_t kMinTimestampSeconds = -62135596800;
  constexpr int64_t kMaxTimestampSeconds = 253402300799;
  if (secs < kMinTimestampSeconds || secs > kMaxTimestampSeconds) {
    return str->loc.Invalid("timestamp out of range");
  }

  Traits::SetInt64(Traits::MustHaveField(desc, 1), msg, secs);
  Traits::SetInt32(Traits::MustHaveField(desc, 2), msg, *nanos);

  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseDuration(JsonLexer& lex,
                                             const Desc<Traits>& desc,
                                             Msg<Traits>& msg) {
  if (lex.Peek(JsonLexer::kNull)) {
    return lex.Expect("null");
  }

  constexpr int64_t kMaxSeconds = int64_t{3652500} * 86400;

  absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);

  size_t int_part_end = 0;
  for (char c : str->value.AsView()) {
    if (!absl::ascii_isdigit(c) && c != '-') {
      break;
    }
    ++int_part_end;
  }
  if (int_part_end == 0) {
    return str->loc.Invalid("duration must start with an integer");
  }

  absl::string_view sec_digits = str->value.AsView().substr(0, int_part_end);
  int64_t secs;
  if (!absl::SimpleAtoi(sec_digits, &secs)) {
    return str->loc.Invalid("duration had bad seconds");
  }

  if (secs > kMaxSeconds || secs < -kMaxSeconds) {
    return str->loc.Invalid("duration out of range");
  }

  absl::string_view rest = str->value.AsView().substr(int_part_end);
  auto nanos = TakeNanosAndAdvance(rest);
  if (!nanos.has_value()) {
    return str->loc.Invalid("duration had bad nanoseconds");
  }

  bool isNegative = (secs < 0) || absl::StartsWith(sec_digits, "-");
  if (isNegative) {
    *nanos *= -1;
  }

  if (rest != "s") {
    return str->loc.Invalid("duration must end with a single 's'");
  }

  Traits::SetInt64(Traits::MustHaveField(desc, 1), msg, secs);
  Traits::SetInt32(Traits::MustHaveField(desc, 2), msg, *nanos);

  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseFieldMask(JsonLexer& lex,
                                              const Desc<Traits>& desc,
                                              Msg<Traits>& msg) {
  absl::StatusOr<LocationWith<MaybeOwnedString>> str = lex.ParseUtf8();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);
  auto paths = str->value.AsView();

  // The special case of the empty string is not handled correctly below,
  // because StrSplit("", ',') is [""], not [].
  if (paths.empty()) {
    return absl::OkStatus();
  }

  // google.protobuf.FieldMask has a single field with number 1.
  auto paths_field = Traits::MustHaveField(desc, 1);
  for (absl::string_view path : absl::StrSplit(paths, ',')) {
    std::string snake_path;
    // Assume approximately six-letter words, so add one extra space for an
    // underscore for every six bytes.
    snake_path.reserve(path.size() * 7 / 6);
    for (char c : path) {
      if (absl::ascii_isdigit(c) || absl::ascii_islower(c) || c == '.') {
        snake_path.push_back(c);
      } else if (absl::ascii_isupper(c)) {
        snake_path.push_back('_');
        snake_path.push_back(absl::ascii_tolower(c));
      } else if (lex.options().allow_legacy_nonconformant_behavior) {
        snake_path.push_back(c);
      } else {
        return str->loc.Invalid("unexpected character in FieldMask");
      }
    }
    Traits::SetString(paths_field, msg, snake_path);
  }

  return absl::OkStatus();
}

template <typename Traits>
class AnyReparseState {
 public:
  AnyReparseState(Field<Traits> value_field, const Desc<Traits>* dyn_desc,
                  MaybeOwnedString storage, const ParseOptions& options,
                  MessagePath* path, JsonLocation loc)
      : value_field_(value_field),
        dyn_desc_(dyn_desc),
        any_text_storage_(std::move(storage)),
        in_(any_text_storage_.AsView().data(),
            any_text_storage_.AsView().size()),
        any_lex_(&in_, options, path, loc) {}

  AnyReparseState(const AnyReparseState&) = delete;
  AnyReparseState& operator=(const AnyReparseState&) = delete;

  Field<Traits> value_field() const { return value_field_; }
  const Desc<Traits>& dyn_desc() const { return *dyn_desc_; }
  JsonLexer& any_lex() { return any_lex_; }

 private:
  Field<Traits> value_field_;
  const Desc<Traits>* dyn_desc_;
  // Declaration order matters: `in_` borrows from `any_text_storage_` and
  // `any_lex_` borrows `&in_`, so members must be initialized in this order and
  // destroyed in reverse order.
  MaybeOwnedString any_text_storage_;
  io::ArrayInputStream in_;
  JsonLexer any_lex_;
};

// Scans an Any JSON object for `@type` and prepares heap-allocated reparse
// state out of line so Pass 1 temporaries and the reparse lexer do not live on
// `ParseAny`'s recursive stack frame.
template <typename Traits>
PROTOBUF_NOINLINE absl::Status PrepareAnyReparse(
    JsonLexer& lex, const Desc<Traits>& desc, Msg<Traits>& msg,
    std::unique_ptr<AnyReparseState<Traits>>& state) {
  // Buffer an entire object. Because @type can occur anywhere, we're forced
  // to do this.
  PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.SkipToToken());
  auto mark = lex.BeginMark();

  // Search for @type, buffering the entire object along the way so we can
  // reparse it.
  std::optional<MaybeOwnedString> type_url;
  bool has_other_keys = false;
  PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.VisitObject(
      [&lex, &type_url, &has_other_keys](auto consume_key) -> absl::Status {
        return consume_key(
            [&lex, &type_url, &has_other_keys](
                LocationWith<MaybeOwnedString>& key) -> absl::Status {
              if (key.value == "@type") {
                if (type_url.has_value()) {
                  return key.loc.Invalid("repeated @type in Any");
                }

                absl::StatusOr<LocationWith<MaybeOwnedString>> maybe_url =
                    lex.ParseUtf8();
                PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(maybe_url);
                type_url = std::move(maybe_url)->value;
                return absl::OkStatus();
              }
              has_other_keys = true;
              return lex.SkipValue();
            });
      }));

  if (!type_url.has_value()) {
    if (!lex.options().allow_legacy_nonconformant_behavior) {
      return mark.loc.Invalid("missing @type in Any");
    }
    if (has_other_keys) {
      return mark.loc.Invalid(
          "in legacy mode, missing @type in Any is only allowed for an "
          "empty object");
    }
    // Empty {} is accepted in legacy mode.
    return absl::OkStatus();
  }

  Traits::SetString(Traits::MustHaveField(desc, 1), msg, type_url->AsView());
  Field<Traits> value_field = Traits::MustHaveField(desc, 2);

  PB_JSON_INTERNAL_DEFINE_OR_RETURN(
      dyn_desc, Traits::FindDynamicType(desc, type_url->AsView()));

  MaybeOwnedString any_text_storage = mark.value.UpToUnread();

  // Copying lex.options() is important; it inherits the recursion limit.
  state = std::make_unique<AnyReparseState<Traits>>(
      value_field, dyn_desc, std::move(any_text_storage), lex.options(),
      &lex.path(), mark.loc);
  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseAny(JsonLexer& lex,
                                        const Desc<Traits>& desc,
                                        Msg<Traits>& msg) {
  std::unique_ptr<AnyReparseState<Traits>> state;
  PB_JSON_INTERNAL_RETURN_IF_ERROR(
      PrepareAnyReparse<Traits>(lex, desc, msg, state));
  if (state == nullptr) {
    return absl::OkStatus();
  }

  return Traits::NewDynamic(
      state->value_field(), state->dyn_desc(), msg,
      [&state](const Desc<Traits>& dyn_desc, Msg<Traits>& dyn_msg) {
        auto pop = state->any_lex().path().Push([&dyn_desc](auto f) {
          f("<any>", FieldDescriptor::TYPE_MESSAGE, Traits::TypeName(dyn_desc));
        });
        return ParseMessage<Traits>(state->any_lex(), dyn_desc, dyn_msg,
                                    /*any_reparse=*/true);
      });
}

// These are mutually recursive with ParseValue.
template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseStructValue(JsonLexer& lex,
                                                const Desc<Traits>& desc,
                                                Msg<Traits>& msg);
template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseListValue(JsonLexer& lex,
                                              const Desc<Traits>& desc,
                                              Msg<Traits>& msg);

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseValueNull(JsonLexer& lex,
                                              const Desc<Traits>& desc,
                                              Msg<Traits>& msg) {
  auto field = Traits::MustHaveField(desc, 1);
  auto pop = lex.path().Push([field](auto f) {
    f(Traits::FieldName(field), Traits::FieldType(field),
      Traits::FieldTypeName(field));
  });

  PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect("null"));
  Traits::SetEnum(field, msg, 0);
  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseValueNumber(JsonLexer& lex,
                                                const Desc<Traits>& desc,
                                                Msg<Traits>& msg) {
  auto field = Traits::MustHaveField(desc, 2);
  auto pop = lex.path().Push([field](auto f) {
    f(Traits::FieldName(field), Traits::FieldType(field),
      Traits::FieldTypeName(field));
  });

  auto number = lex.ParseNumber();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(number);
  Traits::SetDouble(field, msg, number->value);
  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseValueString(JsonLexer& lex,
                                                const Desc<Traits>& desc,
                                                Msg<Traits>& msg) {
  auto field = Traits::MustHaveField(desc, 3);
  auto pop = lex.path().Push([field](auto f) {
    f(Traits::FieldName(field), Traits::FieldType(field),
      Traits::FieldTypeName(field));
  });

  auto str = lex.ParseUtf8();
  PB_JSON_INTERNAL_RETURN_IF_STATUSOR_ERROR(str);
  Traits::SetString(field, msg, str->value.AsView());
  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseValueBool(JsonLexer& lex,
                                              const Desc<Traits>& desc,
                                              Msg<Traits>& msg, bool value) {
  auto field = Traits::MustHaveField(desc, 4);
  auto pop = lex.path().Push([field](auto f) {
    f(Traits::FieldName(field), Traits::FieldType(field),
      Traits::FieldTypeName(field));
  });

  // "Quoted" bools, including non-standard Abseil Atob bools, are not
  // supported, because all strings are treated as genuine JSON strings.
  PB_JSON_INTERNAL_RETURN_IF_ERROR(lex.Expect(value ? "true" : "false"));
  Traits::SetBool(field, msg, value);
  return absl::OkStatus();
}

template <typename Traits>
PROTOBUF_NOINLINE absl::Status ParseValue(JsonLexer& lex,
                                          const Desc<Traits>& desc,
                                          Msg<Traits>& msg) {
  PB_JSON_INTERNAL_DEFINE_OR_RETURN(kind, lex.PeekKind());
  // NOTE: The field numbers 1 through 6 are the numbers of the oneof fields
  // in google.protobuf.Value. Conformance tests verify the correctness of
  // these numbers.
  switch (kind) {
    case JsonLexer::kNull:
      return ParseValueNull<Traits>(lex, desc, msg);
    case JsonLexer::kNum:
      return ParseValueNumber<Traits>(lex, desc, msg);
    case JsonLexer::kStr:
      return ParseValueString<Traits>(lex, desc, msg);
    case JsonLexer::kFalse:
    case JsonLexer::kTrue:
      return ParseValueBool<Traits>(lex, desc, msg, kind == JsonLexer::kTrue);
    case JsonLexer::kObj:
    case JsonLexer::kArr: {
      bool is_obj = kind == JsonLexer::kObj;
      auto field = Traits::MustHaveField(desc, is_obj ? 5 : 6);
      auto pop = lex.path().Push([field](auto f) {
        f(Traits::FieldName(field), Traits::FieldType(field),
          Traits::FieldTypeName(field));
      });

      return Traits::NewMsg(field, msg, [&lex, is_obj](auto& desc, auto& msg) {
        return is_obj ? ParseStructValue<Traits>(lex, desc, msg)
                      : ParseListValue<Traits>(lex, desc, msg);
      });
    }
  }
  internal::Unreachable();
}

template <typename Traits>
absl::Status ParseStructValue(JsonLexer& lex, const Desc<Traits>& desc,
                              Msg<Traits>& msg) {
  auto entry_field = Traits::MustHaveField(desc, 1);
  auto pop = lex.path().Push([entry_field](auto f) {
    f("<struct>", FieldDescriptor::TYPE_MESSAGE,
      Traits::FieldTypeName(entry_field));
  });

  // Parsing a map does the right thing: Struct has a single map<string,
  // Value> field; keys are correctly parsed as strings, and the values
  // recurse into ParseMessage, which will be routed into ParseValue. This
  // results in some extra overhead, but performance is not what we're going
  // for here.
  return ParseMap<Traits>(lex, entry_field, msg);
}

template <typename Traits>
absl::Status ParseListValue(JsonLexer& lex, const Desc<Traits>& desc,
                            Msg<Traits>& msg) {
  auto entry_field = Traits::MustHaveField(desc, 1);
  auto pop = lex.path().Push([entry_field](auto f) {
    f("<list>", FieldDescriptor::TYPE_MESSAGE,
      Traits::FieldTypeName(entry_field));
  });

  // Parsing an array does the right thing: see the analogous comment in
  // ParseStructValue.
  return ParseArray<Traits>(lex, entry_field, msg);
}

enum class FieldAction : uint8_t {
  kParseSingular,
  kParseArray,
  kParseMap,
  kDone,
  kSkipValue,
  kReparseWkt,
};

template <typename Traits>
struct PreparedField {
  std::string name;
  Field<Traits> field{};
  FieldAction action = FieldAction::kDone;
};

// Out of line so key parsing, field lookup, and error formatting do not sit on
// `ParseMessage`'s recursive stack frame.
template <typename Traits, typename ConsumeKey>
PROTOBUF_NOINLINE absl::Status PrepareMessageField(
    JsonLexer& lex, const Desc<Traits>& desc, Msg<Traits>& msg,
    bool any_reparse, GoodParam<ConsumeKey> consume_key,
    PreparedField<Traits>& out) {
  out.action = FieldAction::kDone;
  std::optional<Field<Traits>> field;

  PB_JSON_INTERNAL_RETURN_IF_ERROR(
      consume_key([&lex, &desc, any_reparse, &field,
                   &out](LocationWith<MaybeOwnedString>& name) -> absl::Status {
        absl::string_view key = name.value.AsView();
        // If this is a well-known type, we expect its contents to be inside
        // of a JSON field named "value".
        if (any_reparse) {
          if (key == "@type") {
            out.action = FieldAction::kSkipValue;
            return absl::OkStatus();
          }
          if (ClassifyMessage(Traits::TypeName(desc)) !=
              MessageType::kNotWellKnown) {
            if (key != "value") {
              return lex.Invalid(
                  "fields in a well-known-typed Any must be @type or value");
            }
            out.action = FieldAction::kReparseWkt;
            return absl::OkStatus();
          }
        }

        if (absl::StartsWith(key, "[") && absl::EndsWith(key, "]")) {
          absl::string_view extn_name = key.substr(1, key.size() - 2);
          field = Traits::ExtensionByName(desc, extn_name);

          if (field.has_value()) {
            // The check for whether this is an invalid field occurs below,
            // since it is combined for both extension and non-extension fields.
            auto correct_type_name = Traits::TypeName(desc);
            if (Traits::TypeName(Traits::ContainingType(*field)) !=
                correct_type_name) {
              return lex.Invalid(absl::StrFormat(
                  "'%s' is a known extension name, but is not an extension "
                  "of '%s' as expected",
                  extn_name, correct_type_name));
            }
          }
        } else {
          field = Traits::FieldByName(desc, key);
        }

        if (!field.has_value()) {
          if (!lex.options().ignore_unknown_fields) {
            return lex.Invalid(absl::StrFormat("no such field: '%s'", key));
          }
          out.action = FieldAction::kSkipValue;
          return absl::OkStatus();
        }
        // Construct-and-move rather than `assign` so libc++ can inline SSO
        // copies instead of calling `_LIBCPP_NOINLINE __assign_external`.
        out.name = std::string(key);
        return absl::OkStatus();
      }));

  if (!field.has_value()) {
    return absl::OkStatus();
  }

  // Any `null` values eagerly no-op, except for exactly the special cases of
  // google.protobuf.Value message and google.protobuf.NullValue enum.
  // Note that spec behavior is that we should do duplicate key checking in the
  // case of a null value, but this implementation currently does not
  // (b/519557203).
  if (lex.Peek(JsonLexer::kNull)) {
    MessageType type = ClassifyMessage(Traits::FieldTypeName(*field));
    if (type != MessageType::kValue && type != MessageType::kNull) {
      // Push so `Expect("null")` errors include this field in the path.
      auto pop = lex.path().Push([&out, field = *field](auto f) {
        f(out.name, Traits::FieldType(field), Traits::FieldTypeName(field));
      });
      return lex.Expect("null");
    }
  }

  SeenState seen = Traits::RecordAsSeen(*field, msg);

  // Legacy nonconformant behavior only enforces duplicate key checking for
  // fields within the same oneof, otherwise enforce duplicate keys for all
  // fields.
  if (seen == SeenState::kOneofAlreadySeen ||
      (seen == SeenState::kFieldAlreadySeen &&
       !lex.options().allow_legacy_nonconformant_behavior)) {
    // Push so the duplicate-key error includes this field in the path.
    auto pop = lex.path().Push([&out, field = *field](auto f) {
      f(out.name, Traits::FieldType(field), Traits::FieldTypeName(field));
    });
    return lex.Invalid(absl::StrFormat(
        "'%s' has already been set (either directly or as part of a oneof)",
        out.name));
  }

  // Message and repeated fields are cleared on first sight (meaning, it will
  // clear what was in the message before the parse began), but not cleared
  // in the case of the second occurance of the same key in the same JSON
  // payload (if duplicate keys are accepted, which they are in the current
  // default legacy mode).
  if (seen == SeenState::kFirstSeen &&
      (Traits::IsRepeated(*field) ||
       Traits::FieldType(*field) == FieldDescriptor::TYPE_MESSAGE ||
       Traits::FieldType(*field) == FieldDescriptor::TYPE_GROUP)) {
    Traits::ClearField(*field, msg);
  }

  out.field = *field;
  if (Traits::IsMap(*field)) {
    out.action = FieldAction::kParseMap;
  } else if (Traits::IsRepeated(*field) &&
             !(lex.options().allow_legacy_nonconformant_behavior &&
               !lex.Peek(JsonLexer::kArr))) {
    out.action = FieldAction::kParseArray;
  } else {
    // Also handles the original ESF parser's legacy extension permitting a
    // single element in place of an array for repeated fields.
    out.action = FieldAction::kParseSingular;
  }
  return absl::OkStatus();
}

template <typename Traits>
absl::Status ParseMessage(JsonLexer& lex, const Desc<Traits>& desc,
                          Msg<Traits>& msg, bool any_reparse) {
  if (!any_reparse) {
    MessageType type = ClassifyMessage(Traits::TypeName(desc));
    switch (type) {
      case MessageType::kAny:
        return ParseAny<Traits>(lex, desc, msg);
      case MessageType::kValue:
        return ParseValue<Traits>(lex, desc, msg);
      case MessageType::kStruct:
        return ParseStructValue<Traits>(lex, desc, msg);
      default:
        break;
    }
    // For some types, the ESF parser permits parsing the "non-special" version.
    // It is not clear if this counts as out-of-spec, but we're treating it as
    // such.
    bool is_upcoming_object = lex.Peek(JsonLexer::kObj);
    if (!(is_upcoming_object &&
          lex.options().allow_legacy_nonconformant_behavior)) {
      switch (type) {
        case MessageType::kList:
          return ParseListValue<Traits>(lex, desc, msg);
        case MessageType::kWrapper: {
          return ParseSingular<Traits>(lex, Traits::MustHaveField(desc, 1),
                                       msg);
        }
        case MessageType::kTimestamp:
          return ParseTimestamp<Traits>(lex, desc, msg);
        case MessageType::kDuration:
          return ParseDuration<Traits>(lex, desc, msg);
        case MessageType::kFieldMask:
          return ParseFieldMask<Traits>(lex, desc, msg);
        default:
          break;
      }
    }
  }

  PreparedField<Traits> prepared;
  return lex.VisitObject([&lex, &desc, &msg, any_reparse,
                          &prepared](auto consume_key) -> absl::Status {
    PB_JSON_INTERNAL_RETURN_IF_ERROR(PrepareMessageField<Traits>(
        lex, desc, msg, any_reparse, consume_key, prepared));
    const FieldAction action = prepared.action;
    if (ABSL_PREDICT_TRUE(action == FieldAction::kParseSingular ||
                          action == FieldAction::kParseArray ||
                          action == FieldAction::kParseMap)) {
      auto pop = lex.path().Push([&prepared](auto f) {
        f(prepared.name, Traits::FieldType(prepared.field),
          Traits::FieldTypeName(prepared.field));
      });
      if (ABSL_PREDICT_TRUE(action == FieldAction::kParseSingular)) {
        return ParseSingular<Traits>(lex, prepared.field, msg);
      }
      if (action == FieldAction::kParseArray) {
        return ParseArray<Traits>(lex, prepared.field, msg);
      }
      return ParseMap<Traits>(lex, prepared.field, msg);
    }

    switch (action) {
      case FieldAction::kDone:
        return absl::OkStatus();
      case FieldAction::kSkipValue:
        return lex.SkipValue();
      case FieldAction::kReparseWkt:
        // Parse the upcoming value as the message itself. This is *not* an Any
        // reparse because we do not expect to see @type in the upcoming value.
        return ParseMessage<Traits>(lex, desc, msg, /*any_reparse=*/false);
      case FieldAction::kParseSingular:
      case FieldAction::kParseArray:
      case FieldAction::kParseMap:
        break;
    }
    internal::Unreachable();
  });
}
}  // namespace

absl::Status JsonStreamToMessage(io::ZeroCopyInputStream* input,
                                 Message* message,
                                 json_internal::ParseOptions options) {
  // Pre-existing special case behavior: if a Struct, List, or Value WKT is
  // provided, they do fully get cleared eagerly. All other types have some
  // limited merge behavior instead.
  MessageType type = ClassifyMessage(message->GetDescriptor()->full_name());
  if (type == MessageType::kStruct || type == MessageType::kList ||
      type == MessageType::kValue) {
    message->Clear();
  }

  MessagePath path(message->GetDescriptor()->full_name());
  JsonLexer lex(input, options, &path);

  ParseProto2Descriptor::Msg msg(message);
  absl::Status s =
      ParseMessage<ParseProto2Descriptor>(lex, *message->GetDescriptor(), msg,
                                          /*any_reparse=*/false);
  if (s.ok() && !lex.AtEof()) {
    s = absl::InvalidArgumentError(
        "extraneous characters after end of JSON object");
  }

  if (PROTOBUF_DEBUG) {
    ABSL_DLOG(INFO) << "json2/status: " << s;
    ABSL_DLOG(INFO) << "json2/output: " << message->DebugString();
  }
  return s;
}

absl::Status JsonToBinaryStream(google::protobuf::util::TypeResolver* resolver,
                                const std::string& type_url,
                                io::ZeroCopyInputStream* json_input,
                                io::ZeroCopyOutputStream* binary_output,
                                json_internal::ParseOptions options) {
  // NOTE: Most of the contortions in this function are to allow for capture of
  // input and output of the parser in ABSL_DLOG mode. Destruction order is very
  // critical in this function, because io::ZeroCopy*Stream types usually only
  // flush on destruction.

  // For ABSL_DLOG, we would like to print out the input and output, which
  // requires buffering both instead of doing "zero copy". This block, and the
  // one at the end of the function, set up and tear down interception of the
  // input and output streams.
  std::string copy;
  std::string out;
  std::optional<io::ArrayInputStream> tee_input;
  std::optional<io::StringOutputStream> tee_output;
  if (PROTOBUF_DEBUG) {
    const void* data;
    int len;
    while (json_input->Next(&data, &len)) {
      copy.resize(copy.size() + len);
      std::memcpy(&copy[copy.size() - len], data, len);
    }
    tee_input.emplace(copy.data(), copy.size());
    tee_output.emplace(&out);
    ABSL_DLOG(INFO) << "json2/input: " << absl::CHexEscape(copy);
  }

  // This scope forces the CodedOutputStream inside of `msg` to flush before we
  // possibly handle logging the binary protobuf output.
  absl::Status s;
  {
    MessagePath path(type_url);
    JsonLexer lex(tee_input.has_value() ? &*tee_input : json_input, options,
                  &path);
    Msg<ParseProto3Type> msg(tee_output.has_value() ? &*tee_output
                                                    : binary_output);

    ResolverPool pool(resolver);
    PB_JSON_INTERNAL_DEFINE_OR_RETURN(desc, pool.FindMessage(type_url));

    s = ParseMessage<ParseProto3Type>(lex, *desc, msg, /*any_reparse=*/false);
    if (s.ok() && !lex.AtEof()) {
      s = absl::InvalidArgumentError(
          "extraneous characters after end of JSON object");
    }
  }

  if (PROTOBUF_DEBUG) {
    tee_output.reset();  // Flush the output stream.
    io::zc_sink_internal::ZeroCopyStreamByteSink(binary_output)
        .Append(out.data(), out.size());
    ABSL_DLOG(INFO) << "json2/status: " << s;
    ABSL_DLOG(INFO) << "json2/output: " << absl::BytesToHexString(out);
  }

  return s;
}
}  // namespace json_internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
