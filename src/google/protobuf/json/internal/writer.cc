// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/json/internal/writer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

#include "absl/algorithm/container.h"
#include "absl/base/config.h"
#include "absl/log/absl_check.h"
#include "absl/numeric/bits.h"
#include "absl/strings/string_view.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace json_internal {

// Tries to write a non-finite double if necessary; returns false if
// nothing was written.
bool JsonWriter::MaybeWriteSpecialFp(double val) {
  if (val == std::numeric_limits<double>::infinity()) {
    Write("\"Infinity\"");
  } else if (val == -std::numeric_limits<double>::infinity()) {
    Write("\"-Infinity\"");
  } else if (std::isnan(val)) {
    Write("\"NaN\"");
  } else {
    return false;
  }
  return true;
}

void JsonWriter::WriteBase64(absl::string_view str) {
  // This is the regular base64, not the "web-safe" version.
  static constexpr char kBase64[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  if (str.empty()) {
    Write("\"\"");
    return;
  }

  const auto* ptr = reinterpret_cast<const uint8_t*>(str.data());
  size_t remaining = str.size();

  // Buffer output on the stack to amortize ZeroCopyStreamByteSink::Append
  // calls. Flush once at least kFlushSize bytes are buffered: a mid-loop flush
  // writes at most kFlushSize + 3 bytes, and an unflushed final chunk plus a
  // 4-byte padded tail and closing quote writes at most kFlushSize + 4 bytes.
  constexpr size_t kFlushSize = 512;
  char buf[kFlushSize + 8];
  char* out = buf;
  *out++ = '"';

  while (remaining >= 3) {
    size_t buffered = static_cast<size_t>(out - buf);
    size_t groups =
        std::min<size_t>(remaining / 3, (kFlushSize - buffered + 3) / 4);
    for (size_t g = 0; g < groups; ++g) {
      uint32_t v = (static_cast<uint32_t>(ptr[0]) << 16) |
                   (static_cast<uint32_t>(ptr[1]) << 8) |
                   static_cast<uint32_t>(ptr[2]);
      out[0] = kBase64[(v >> 18) & 0x3f];
      out[1] = kBase64[(v >> 12) & 0x3f];
      out[2] = kBase64[(v >> 6) & 0x3f];
      out[3] = kBase64[v & 0x3f];
      ptr += 3;
      out += 4;
    }
    remaining -= groups * 3;
    size_t len = static_cast<size_t>(out - buf);
    if (len >= kFlushSize) {
      ABSL_DCHECK_LE(len, sizeof(buf));
      Write(absl::string_view(buf, len));
      out = buf;
    }
  }

  switch (remaining) {
    case 2: {
      uint32_t v = (static_cast<uint32_t>(ptr[0]) << 16) |
                   (static_cast<uint32_t>(ptr[1]) << 8);
      out[0] = kBase64[(v >> 18) & 0x3f];
      out[1] = kBase64[(v >> 12) & 0x3f];
      out[2] = kBase64[(v >> 6) & 0x3f];
      out[3] = '=';
      out += 4;
      break;
    }
    case 1: {
      uint32_t b0 = ptr[0];
      out[0] = kBase64[b0 >> 2];
      out[1] = kBase64[(b0 & 0x3) << 4];
      out[2] = '=';
      out[3] = '=';
      out += 4;
      break;
    }
  }

  *out++ = '"';
  size_t len = static_cast<size_t>(out - buf);
  ABSL_DCHECK_LE(len, sizeof(buf));
  Write(absl::string_view(buf, len));
}

// The minimum value of a unicode high-surrogate code unit in the utf-16
// encoding. A high-surrogate is also known as a leading-surrogate.
// See http://www.unicode.org/glossary/#high_surrogate_code_unit
static constexpr uint16_t kMinHighSurrogate = 0xd800;

// The minimum value of a unicode low-surrogate code unit in the utf-16
// encoding. A low-surrogate is also known as a trailing-surrogate.
// See http://www.unicode.org/glossary/#low_surrogate_code_unit
static constexpr uint16_t kMinLowSurrogate = 0xdc00;

// The maximum value of a unicode low-surrogate code unit in the utf-16
// encoding. A low-surrogate is also known as a trailing surrogate.
// See http://www.unicode.org/glossary/#low_surrogate_code_unit
static constexpr uint16_t kMaxLowSurrogate = 0xdfff;

// The minimum value of a unicode supplementary code point.
// See http://www.unicode.org/glossary/#supplementary_code_point
static constexpr uint32_t kMinSupplementaryCodePoint = 0x010000;

// The maximum value of a unicode code point.
// See http://www.unicode.org/glossary/#code_point
static constexpr uint32_t kMaxCodePoint = 0x10ffff;

// Indicates decoding failure; not a valid Unicode scalar.
static constexpr uint32_t kErrorSentinel = 0xaaaaaaaa;

// A Unicode Scalar encoded two ways.
struct Utf8Scalar {
  // The Unicode scalar value as a 32-bit integer. If decoding failed, this
  // is equal to kErrorSentinel.
  uint32_t u32;
  // The Unicode scalar value encoded as UTF-8 bytes. May not reflect the
  // contents of `u32` if it is kErrorSentinel.
  absl::string_view utf8;
};

// Parses a single UTF-8-encoded Unicode scalar from `str`. Returns a pair of
// the scalar and the UTF-8-encoded content corresponding to it from `str`.
//
// Returns U+FFFD on failure, and consumes an unspecified number of bytes in
// doing so.
static Utf8Scalar ConsumeUtf8Scalar(absl::string_view& str) {
  ABSL_DCHECK(!str.empty());
  uint32_t scalar = static_cast<uint8_t>(str[0]);
  const char* start = str.data();
  size_t len = 1;

  str = str.substr(1);

  // Verify this is valid UTF-8. UTF-8 is a varint encoding satisfying
  // one of the following (big-endian) patterns:
  //
  // 0b0xxxxxxx
  // 0b110xxxxx'10xxxxxx
  // 0b1110xxxx'10xxxxxx'10xxxxxx
  // 0b11110xxx'10xxxxxx'10xxxxxx'10xxxxxx
  //
  // We don't need to decode it; just validate it.
  int lookahead = 0;
  switch (absl::countl_one(static_cast<uint8_t>(scalar))) {
    case 0:
      break;
    case 2:
      lookahead = 1;
      scalar &= (1 << 5) - 1;
      break;
    case 3:
      lookahead = 2;
      scalar &= (1 << 4) - 1;
      break;
    case 4:
      lookahead = 3;
      scalar &= (1 << 3) - 1;
      break;
    default:
      scalar = kErrorSentinel;
      break;
  }

  for (int i = 0; i < lookahead; ++i) {
    if (str.empty()) {
      scalar = kErrorSentinel;
      break;
    }

    uint8_t next = str[0];
    str = str.substr(1);
    ++len;

    // Looking for top 2 bits are 0b10.
    if (next >> 6 != 2) {
      scalar = kErrorSentinel;
      break;
    }
    next &= (1 << 6) - 1;
    scalar <<= 6;
    scalar |= next;
  }

  if (scalar > kMaxCodePoint) {
    scalar = kErrorSentinel;
  }

  return {scalar, absl::string_view(start, len)};
}

// Decides whether we must escape `scalar`.
//
// If the given Unicode scalar would not use a \u escape, `custom_escape` will
// be set to a non-empty string.
static bool MustEscape(uint32_t scalar, absl::string_view& custom_escape) {
  switch (scalar) {
    // These escapes are defined by the JSON spec. We do not escape /.
    case '\n':
      custom_escape = R"(\n)";
      return true;
    case '\r':
      custom_escape = R"(\r)";
      return true;
    case '\t':
      custom_escape = R"(\t)";
      return true;
    case '\"':
      custom_escape = R"(\")";
      return true;
    case '\f':
      custom_escape = R"(\f)";
      return true;
    case '\b':
      custom_escape = R"(\b)";
      return true;
    case '\\':
      custom_escape = R"(\\)";
      return true;

    case kErrorSentinel:
      // Decoding failure turns into spaces, *not* replacement characters. We
      // handle this separately from "normal" spaces so that it follows the
      // escaping code-path.
      //
      // Note that literal replacement characters in the input string DO NOT
      // get turned into spaces; this is only for decoding failures!
      custom_escape = " ";
      return true;

    // These are not required by the JSON spec, but help
    // to prevent security bugs in JavaScript.
    //
    // These were originally present in the ESF parser, so they are kept for
    // legacy compatibility (and because escaping most of these is in good
    // taste, regardless).
    case '<':
    case '>':
    case 0xfeff:      // Zero width no-break space.
    case 0xfff9:      // Interlinear annotation anchor.
    case 0xfffa:      // Interlinear annotation separator.
    case 0xfffb:      // Interlinear annotation terminator.
    case 0x00ad:      // Soft-hyphen.
    case 0x06dd:      // Arabic end of ayah.
    case 0x070f:      // Syriac abbreviation mark.
    case 0x17b4:      // Khmer vowel inherent Aq.
    case 0x17b5:      // Khmer vowel inherent Aa.
    case 0x000e0001:  // Language tag.
      return true;
    default:
      static constexpr std::pair<uint32_t, uint32_t> kEscapedRanges[] = {
          {0x0000, 0x001f},          // ASCII control.
          {0x007f, 0x009f},          // High ASCII bytes.
          {0x0600, 0x0603},          // Arabic signs.
          {0x200b, 0x200f},          // Zero width etc.
          {0x2028, 0x202e},          // Separators etc.
          {0x2060, 0x2064},          // Invisible etc.
          {0x206a, 0x206f},          // Shaping etc.
          {0x0001d173, 0x0001d17a},  // Music formatting.
          {0x000e0020, 0x000e007f},  // TAG symbols.
      };

      return absl::c_any_of(kEscapedRanges, [scalar](auto range) {
        return range.first <= scalar && scalar <= range.second;
      });
  }
}

namespace {

inline bool IsUnsafeJsonByte(uint8_t c) {
  // Printable ASCII is [0x20, 0x7e]. Anything outside that range, or one of
  // '"', '\\', '<', '>', must take the full UTF-8 / escaping path.
  return static_cast<uint8_t>(c - 0x20) >= 0x5f || c == '"' || c == '\\' ||
         c == '<' || c == '>';
}

constexpr uint64_t RepeatByte(uint8_t b) { return 0x0101010101010101ULL * b; }

// Returns a bitmask whose bit (8 * k + 7) is 1 iff byte k of `w` satisfies
// IsUnsafeJsonByte. Every addition is carry-free across bytes because `low`
// clears bit 7 of every byte (each lane <= 0x7f):
//   - `low + RepeatByte(0x01)` sets bit 7 iff lane == 0x7f (max 0x80)
//   - `low + RepeatByte(0x60)` sets bit 7 iff lane >= 0x20 (max 0xdf)
//   - `(low ^ RepeatByte(t)) + RepeatByte(0x7f)` clears bit 7 iff lane == t
//     (max 0xfe)
//   - '<' (0x3c) and '>' (0x3e) differ only in bit 1, so masking with 0x7d
//     and XORing with '<' matches both in a single carry-free test.
inline uint64_t UnsafeJsonByteMask(uint64_t w) {
  constexpr uint64_t kLoMask = RepeatByte(0x7f);
  constexpr uint64_t kHiMask = RepeatByte(0x80);
  uint64_t low = w & kLoMask;
  uint64_t hi_or_del = w | (low + RepeatByte(0x01));
  uint64_t safe_lo = (low + RepeatByte(0x60)) &
                     ((low ^ RepeatByte('"')) + kLoMask) &
                     ((low ^ RepeatByte('\\')) + kLoMask) &
                     (((low & RepeatByte(0x7d)) ^ RepeatByte('<')) + kLoMask);
  return (hi_or_del | ~safe_lo) & kHiMask;
}

size_t FindUnsafeJsonByte(const char* data, size_t n) {
  size_t i = 0;
  while (i + sizeof(uint64_t) <= n) {
    uint64_t w;
    std::memcpy(&w, data + i, sizeof(w));
    uint64_t mask = UnsafeJsonByteMask(w);
    if (mask != 0) {
#if defined(ABSL_IS_BIG_ENDIAN)
      return i + static_cast<size_t>(absl::countl_zero(mask) >> 3);
#else
      return i + static_cast<size_t>(absl::countr_zero(mask) >> 3);
#endif
    }
    i += sizeof(uint64_t);
  }
  while (i < n && !IsUnsafeJsonByte(static_cast<uint8_t>(data[i]))) {
    ++i;
  }
  return i;
}

void FormatUEscape(uint16_t val, char* out) {
  static constexpr char kHex[] = "0123456789abcdef";
  out[0] = '\\';
  out[1] = 'u';
  out[2] = kHex[(val >> 12) & 0xf];
  out[3] = kHex[(val >> 8) & 0xf];
  out[4] = kHex[(val >> 4) & 0xf];
  out[5] = kHex[val & 0xf];
}

}  // namespace

void JsonWriter::WriteEscapedUtf8(absl::string_view str) {
  while (!str.empty()) {
    size_t safe_len = FindUnsafeJsonByte(str.data(), str.size());
    if (safe_len > 0) {
      Write(str.substr(0, safe_len));
      str.remove_prefix(safe_len);
      if (str.empty()) {
        break;
      }
    }

    // Stay on the UTF-8 / escaping path across consecutive non-ASCII or
    // escaped characters so dense UTF-8 and escape runs do not re-enter SWAR
    // only to reject byte 0.
    do {
      auto scalar = ConsumeUtf8Scalar(str);
      absl::string_view custom_escape;

      if (!MustEscape(scalar.u32, custom_escape)) {
        Write(scalar.utf8);
        continue;
      }

      if (!custom_escape.empty()) {
        Write(custom_escape);
        continue;
      }

      if (scalar.u32 < 0x10000) {
        WriteUEscape(scalar.u32);
        continue;
      }

      uint16_t lo = (scalar.u32 & (kMaxLowSurrogate - kMinLowSurrogate)) +
                    kMinLowSurrogate;
      uint16_t hi = (scalar.u32 >> 10) +
                    (kMinHighSurrogate - (kMinSupplementaryCodePoint >> 10));
      char hex[12];
      FormatUEscape(hi, hex);
      FormatUEscape(lo, hex + 6);
      Write(absl::string_view(hex, sizeof(hex)));
    } while (!str.empty() && IsUnsafeJsonByte(static_cast<uint8_t>(str[0])));
  }
}

void JsonWriter::WriteUEscape(uint16_t val) {
  char hex[6];
  FormatUEscape(val, hex);
  Write(absl::string_view(hex, sizeof(hex)));
}
}  // namespace json_internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
