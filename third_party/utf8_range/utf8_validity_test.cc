#include "utf8_validity.h"

#include <cstddef>
#include <cstring>
#include <memory>
#include <string>

#include <gtest/gtest.h>
#include "absl/strings/string_view.h"

namespace utf8_range {

TEST(Utf8Validity, SpanStructurallyValid) {
  // Test simple good strings
  EXPECT_EQ(4, SpanStructurallyValid("abcd"));
  EXPECT_EQ(4, SpanStructurallyValid(absl::string_view("a\0cd", 4)));  // NULL
  EXPECT_EQ(4, SpanStructurallyValid("ab\xc2\x81"));                   // 2-byte
  EXPECT_EQ(4, SpanStructurallyValid("a\xe2\x81\x81"));                // 3-byte
  EXPECT_EQ(4, SpanStructurallyValid("\xf2\x81\x81\x81"));             // 4

  // Test simple bad strings
  EXPECT_EQ(3, SpanStructurallyValid("abc\x80"));           // bad char
  EXPECT_EQ(3, SpanStructurallyValid("abc\xc2"));           // trunc 2
  EXPECT_EQ(2, SpanStructurallyValid("ab\xe2\x81"));        // trunc 3
  EXPECT_EQ(1, SpanStructurallyValid("a\xf2\x81\x81"));     // trunc 4
  EXPECT_EQ(2, SpanStructurallyValid("ab\xc0\x81"));        // not 1
  EXPECT_EQ(1, SpanStructurallyValid("a\xe0\x81\x81"));     // not 2
  EXPECT_EQ(0, SpanStructurallyValid("\xf0\x81\x81\x81"));  // not 3
  EXPECT_EQ(0, SpanStructurallyValid("\xf4\xbf\xbf\xbf"));  // big
  // surrogate min, max
  EXPECT_EQ(0, SpanStructurallyValid("\xED\xA0\x80"));  // U+D800
  EXPECT_EQ(0, SpanStructurallyValid("\xED\xBF\xBF"));  // U+DFFF

  // non-shortest forms should all return false
  EXPECT_EQ(0, SpanStructurallyValid("\xc0\x80"));
  EXPECT_EQ(0, SpanStructurallyValid("\xc1\xbf"));
  EXPECT_EQ(0, SpanStructurallyValid("\xe0\x80\x80"));
  EXPECT_EQ(0, SpanStructurallyValid("\xe0\x9f\xbf"));
  EXPECT_EQ(0, SpanStructurallyValid("\xf0\x80\x80\x80"));
  EXPECT_EQ(0, SpanStructurallyValid("\xf0\x83\xbf\xbf"));

  // This string unchecked caused GWS to crash 7/2006:
  // invalid sequence 0xc7 0xc8 0xcd 0xcb
  EXPECT_EQ(0, SpanStructurallyValid("\xc7\xc8\xcd\xcb"));
}

TEST(Utf8Validity, IsStructurallyValid) {
  // Test simple good strings
  EXPECT_TRUE(IsStructurallyValid("abcd"));
  EXPECT_TRUE(IsStructurallyValid(absl::string_view("a\0cd", 4)));  // NULL
  EXPECT_TRUE(IsStructurallyValid("ab\xc2\x81"));                   // 2-byte
  EXPECT_TRUE(IsStructurallyValid("a\xe2\x81\x81"));                // 3-byte
  EXPECT_TRUE(IsStructurallyValid("\xf2\x81\x81\x81"));             // 4

  // Test simple bad strings
  EXPECT_FALSE(IsStructurallyValid("abc\x80"));           // bad char
  EXPECT_FALSE(IsStructurallyValid("abc\xc2"));           // trunc 2
  EXPECT_FALSE(IsStructurallyValid("ab\xe2\x81"));        // trunc 3
  EXPECT_FALSE(IsStructurallyValid("a\xf2\x81\x81"));     // trunc 4
  EXPECT_FALSE(IsStructurallyValid("ab\xc0\x81"));        // not 1
  EXPECT_FALSE(IsStructurallyValid("a\xe0\x81\x81"));     // not 2
  EXPECT_FALSE(IsStructurallyValid("\xf0\x81\x81\x81"));  // not 3
  EXPECT_FALSE(IsStructurallyValid("\xf4\xbf\xbf\xbf"));  // big
  // surrogate min, max
  EXPECT_FALSE(IsStructurallyValid("\xED\xA0\x80"));  // U+D800
  EXPECT_FALSE(IsStructurallyValid("\xED\xBF\xBF"));  // U+DFFF

  // non-shortest forms should all return false
  EXPECT_FALSE(IsStructurallyValid("\xc0\x80"));
  EXPECT_FALSE(IsStructurallyValid("\xc1\xbf"));
  EXPECT_FALSE(IsStructurallyValid("\xe0\x80\x80"));
  EXPECT_FALSE(IsStructurallyValid("\xe0\x9f\xbf"));
  EXPECT_FALSE(IsStructurallyValid("\xf0\x80\x80\x80"));
  EXPECT_FALSE(IsStructurallyValid("\xf0\x83\xbf\xbf"));

  // This string unchecked caused GWS to crash 7/2006:
  // invalid sequence 0xc7 0xc8 0xcd 0xcb
  EXPECT_FALSE(IsStructurallyValid("\xc7\xc8\xcd\xcb"));
}

TEST(Utf8Validity, ShortAsciiAndBoundaryLengths) {
  EXPECT_TRUE(IsStructurallyValid(absl::string_view(nullptr, 0)));
  EXPECT_EQ(0, SpanStructurallyValid(absl::string_view(nullptr, 0)));

  // Use exact-sized heap allocations (no NUL terminator or capacity slack) so
  // ASan redzones immediately follow data + len.
  for (size_t len = 1; len <= 64; ++len) {
    auto buf = std::make_unique<char[]>(len);
    for (char fill : {'\x00', 'a', '\x7f'}) {
      std::memset(buf.get(), fill, len);
      absl::string_view sv(buf.get(), len);
      EXPECT_TRUE(IsStructurallyValid(sv)) << "len=" << len;
      EXPECT_EQ(len, SpanStructurallyValid(sv)) << "len=" << len;
    }

    if (len <= 40) {
      std::memset(buf.get(), 'a', len);
      for (size_t pos = 0; pos < len; ++pos) {
        for (char bad_byte : {'\x80', '\xff'}) {
          buf[pos] = bad_byte;
          absl::string_view sv(buf.get(), len);
          EXPECT_FALSE(IsStructurallyValid(sv))
              << "len=" << len << " pos=" << pos;
          EXPECT_EQ(pos, SpanStructurallyValid(sv))
              << "len=" << len << " pos=" << pos;
        }
        buf[pos] = 'a';
      }
    }
  }

  // Valid and truncated multi-byte sequences across 0..31B and >=32B
  // boundaries.
  for (const std::string& cp :
       {std::string("\xc2\xa2"), std::string("\xe2\x82\xac"),
        std::string("\xf0\x9f\x98\x80")}) {
    for (size_t prefix : {0, 1, 3, 4, 7, 8, 15, 16, 23, 24, 30, 31, 32}) {
      for (size_t suffix : {0, 1, 7, 16}) {
        std::string s =
            std::string(prefix, 'a') + cp + std::string(suffix, 'z');
        EXPECT_TRUE(IsStructurallyValid(s))
            << "prefix=" << prefix << " suffix=" << suffix;
        EXPECT_EQ(s.size(), SpanStructurallyValid(s))
            << "prefix=" << prefix << " suffix=" << suffix;

        std::string trunc = std::string(prefix, 'a') +
                            cp.substr(0, cp.size() - 1) +
                            std::string(suffix, 'z');
        EXPECT_FALSE(IsStructurallyValid(trunc))
            << "prefix=" << prefix << " suffix=" << suffix;
        EXPECT_EQ(prefix, SpanStructurallyValid(trunc))
            << "prefix=" << prefix << " suffix=" << suffix;
      }
    }
  }
}

}  // namespace utf8_range
