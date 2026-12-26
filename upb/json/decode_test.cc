// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "upb/json/decode.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "google/protobuf/duration.upb.h"
#include "google/protobuf/duration.upbdefs.h"
#include "google/protobuf/timestamp.upb.h"
#include "google/protobuf/timestamp.upbdefs.h"
#include "google/protobuf/descriptor.upb.h"
#include <gtest/gtest.h>
#include "google/protobuf/json/json_enumval_custom_string.upb.h"
#include "google/protobuf/json/json_enumval_custom_string.upbdefs.h"
#include "upb/base/status.hpp"
#include "upb/base/string_view.h"
#include "upb/base/upcast.h"
#include "upb/json/encode.h"
#include "upb/json/test.upb.h"
#include "upb/json/test.upbdefs.h"
#include "upb/mem/arena.h"
#include "upb/mem/arena.hpp"
#include "upb/message/message.h"
#include "upb/mini_table/message.h"
#include "upb/reflection/def.h"
#include "upb/reflection/def.hpp"

static bool JsonDecodeGeneric(const char* json, upb_Message* msg,
                              const upb_MessageDef* (*getmsgdef)(upb_DefPool*),
                              upb_Arena* arena) {
  upb::Status status;
  upb::DefPool defpool;
  const upb_MessageDef* m = getmsgdef(defpool.ptr());
  EXPECT_TRUE(m != nullptr);

  int options = 0;
  return upb_JsonDecode(json, strlen(json), msg, m, defpool.ptr(), options,
                        arena, status.ptr());
}

static upb_test_Box* JsonDecode(const char* json, upb_Arena* a) {
  upb_test_Box* box = upb_test_Box_new(a);
  if (JsonDecodeGeneric(json, UPB_UPCAST(box), upb_test_Box_getmsgdef, a)) {
    return box;
  }
  return nullptr;
}

static json_enumval_custom_string_Knight* JsonDecodeKnight(const char* json,
                                                           upb_Arena* a) {
  json_enumval_custom_string_Knight* knight =
      json_enumval_custom_string_Knight_new(a);
  if (JsonDecodeGeneric(json, UPB_UPCAST(knight),
                        json_enumval_custom_string_Knight_getmsgdef, a)) {
    return knight;
  }
  return nullptr;
}

struct FloatTest {
  const char* json;
  float f;
};

static const FloatTest kFloatTestsPass[] = {
    {R"({"f": 0})", 0},
    {R"({"f": 1})", 1},
    {R"({"f": 1.000000})", 1},
    {R"({"f": 1.5e1})", 15},
    {R"({"f": 15e-1})", 1.5},
    {R"({"f": -3.5})", -3.5},
    {R"({"f": 3.402823e38})", 3.402823e38},
    {R"({"f": -3.402823e38})", -3.402823e38},
    {R"({"f": 340282346638528859811704183484516925440.0})",
     340282346638528859811704183484516925440.0},
    {R"({"f": -340282346638528859811704183484516925440.0})",
     -340282346638528859811704183484516925440.0},
};

static const FloatTest kFloatTestsFail[] = {
    {R"({"f": 1z})", 0},
    {R"({"f": 3.4028236e+38})", 0},
    {R"({"f": -3.4028236e+38})", 0},
};

// Decode some floats.
TEST(JsonTest, DecodeFloats) {
  upb::Arena a;

  for (const auto& test : kFloatTestsPass) {
    upb_test_Box* box = JsonDecode(test.json, a.ptr());
    EXPECT_NE(box, nullptr);
    float f = upb_test_Box_f(box);
    EXPECT_EQ(f, test.f);
  }

  for (const auto& test : kFloatTestsFail) {
    upb_test_Box* box = JsonDecode(test.json, a.ptr());
    EXPECT_EQ(box, nullptr);
  }
}

TEST(JsonTest, DecodeConflictJsonName) {
  upb::Arena a;
  std::string json_string = R"({"value": 2})";
  upb_test_Box* box = JsonDecode(json_string.c_str(), a.ptr());
  EXPECT_EQ(2, upb_test_Box_new_value(box));
  EXPECT_EQ(0, upb_test_Box_value(box));
}

TEST(JsonTest, RejectsBadTrailingCharacters) {
  upb::Arena a;
  std::string json_string = R"({}abc)";
  upb_test_Box* box = JsonDecode(json_string.c_str(), a.ptr());
  EXPECT_EQ(box, nullptr);
}

TEST(JsonTest, AcceptsTrailingWhitespace) {
  upb::Arena a;
  std::string json_string = "{} \n \r\n \t\t";
  upb_test_Box* box = JsonDecode(json_string.c_str(), a.ptr());
  EXPECT_NE(box, nullptr);
}

// Regression: jsondec_base64_tablelookup() previously indexed a 256-byte
// signed-char table with table[(unsigned)ch], which let C integer
// promotion sign-extend bytes >= 0x80 into negative ints, producing
// OOB reads ~4 GiB past the table. Decoding a bytes-typed field whose
// JSON string contains high-bit-set bytes (e.g. the UTF-8 encoding of
// \u0080 = 0xC2 0x80) must fail gracefully without OOB-reading.
TEST(JsonTest, RejectsBase64WithHighBitBytes) {
  upb::Arena a;
  std::string json_string = R"({"data":"\u0080\u0080\u0080\u0080"})";
  upb_test_Box* box = JsonDecode(json_string.c_str(), a.ptr());
  EXPECT_EQ(box, nullptr);
}

// Test decoding when the enum value has no custom string option set, falling
// back to the default enum value name.
TEST(JsonTest, DecodeEnumMissingCustomStringOption) {
  upb::Arena a;
  std::string json = R"({"armor":"ARMOR_GORGET"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GORGET,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when a standard custom string option is provided.
TEST(JsonTest, DecodeEnumWithCustomString) {
  upb::Arena a;
  std::string json = R"({"armor":"gr8 helm"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GREAT_HELM,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when the custom string option contains escaped double quotes.
TEST(JsonTest, DecodeEnumCustomStringWithEscapedQuotes) {
  upb::Arena a;
  std::string json = "{\"armor\":\"a\\\"b\"}";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GAUNTLET,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when the custom string option is an empty string ("").
TEST(JsonTest, DecodeEnumEmptyCustomString) {
  upb::Arena a;
  std::string json = R"({"armor":""})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_COIF,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when the custom string option contains escaped control
// characters (tab and newline).
TEST(JsonTest, DecodeEnumCustomStringWithEscapedControlChars) {
  upb::Arena a;
  std::string json = R"({"armor":"p\taul\ndron"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_PAULDRON,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding an enum value passed as a raw integer literal.
TEST(JsonTest, DecodeEnumFromIntegerLiteral) {
  upb::Arena a;
  std::string json = R"({"armor":1})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GREAT_HELM,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding by raw enum name even when a custom string option is defined.
TEST(JsonTest, DecodeEnumRawNameWhenCustomStringDefined) {
  upb::Arena a;
  std::string json = R"({"armor":"ARMOR_GREAT_HELM"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GREAT_HELM,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when the custom string option is enclosed within double quotes.
TEST(JsonTest, DecodeEnumCustomStringEnclosedInQuotes) {
  upb::Arena a;
  std::string json = "{\"armor\":\"\\\"plate\\\"\"}";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_PLATE,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding a custom string that maps to aliased enum values.
TEST(JsonTest, DecodeEnumAliasedCustomString) {
  upb::Arena a;
  std::string json = R"({"armor":"sabaton"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_SABATON,
            json_enumval_custom_string_Knight_armor(knight));
  EXPECT_EQ(json_enumval_custom_string_ARMOR_SOLLERET,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding when the custom string option consists of numeric digits ("8").
TEST(JsonTest, DecodeEnumNumericCustomString) {
  upb::Arena a;
  std::string json = R"({"armor":"8"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_HACHI_MAI_DO,
            json_enumval_custom_string_Knight_armor(knight));
}

// Test decoding an enum value whose custom string option is identical to its
// original enum value name. Also verify that normal name lookup by original
// name is not marked as JSON-only.
TEST(JsonTest, DecodeEnumCustomStringSameAsName) {
  upb::Arena a;
  std::string json = R"({"armor":"ARMOR_GREAVES"})";
  json_enumval_custom_string_Knight* knight =
      JsonDecodeKnight(json.c_str(), a.ptr());
  EXPECT_NE(knight, nullptr);
  EXPECT_EQ(json_enumval_custom_string_ARMOR_GREAVES,
            json_enumval_custom_string_Knight_armor(knight));

  upb::DefPool defpool;
  const upb_MessageDef* m =
      json_enumval_custom_string_Knight_getmsgdef(defpool.ptr());
  ASSERT_NE(m, nullptr);
  const upb_FieldDef* f = upb_MessageDef_FindFieldByName(m, "armor");
  ASSERT_NE(f, nullptr);
  const upb_EnumDef* e = upb_FieldDef_EnumSubDef(f);
  ASSERT_NE(e, nullptr);
  const upb_EnumValueDef* ev = upb_EnumDef_FindValueByName(e, "ARMOR_GREAVES");
  ASSERT_NE(ev, nullptr);
  EXPECT_EQ(upb_EnumValueDef_Number(ev),
            json_enumval_custom_string_ARMOR_GREAVES);
}

// Test that decoding fails on case mismatch against a custom string.
TEST(JsonTest, DecodeEnumCustomStringCaseMismatchFails) {
  upb::Arena a;
  std::string json = "{\"armor\":\"A\\\"b\"}";
  EXPECT_EQ(JsonDecodeKnight(json.c_str(), a.ptr()), nullptr);
}

// Test that decoding fails on case mismatch against a raw enum name.
TEST(JsonTest, DecodeEnumRawNameCaseMismatchFails) {
  upb::Arena a;
  std::string json = R"({"armor":"armor_GAUNtlet"})";
  EXPECT_EQ(JsonDecodeKnight(json.c_str(), a.ptr()), nullptr);
}

// Test that decoding fails on an unknown enum value string.
TEST(JsonTest, DecodeEnumUnknownStringFails) {
  upb::Arena a;
  std::string json = R"({"armor":"UNKNOWN_1"})";
  EXPECT_EQ(JsonDecodeKnight(json.c_str(), a.ptr()), nullptr);
}

// Test that decoding fails when the JSON payload is an array.
TEST(JsonTest, DecodeEnumInvalidArrayPayloadFails) {
  upb::Arena a;
  std::string json = R"({"armor":["gr8 helm"]})";
  EXPECT_EQ(JsonDecodeKnight(json.c_str(), a.ptr()), nullptr);
}

// Test that decoding fails when the JSON payload is a boolean.
TEST(JsonTest, DecodeEnumInvalidBooleanPayloadFails) {
  upb::Arena a;
  std::string json = R"({"armor":true})";
  EXPECT_EQ(JsonDecodeKnight(json.c_str(), a.ptr()), nullptr);
}

#include "upb/mem/alloc.h"

struct FailAfterAlloc {
  upb_alloc alloc;
  int limit;
  int count;
};

static void* FailAfterAllocFunc(upb_alloc* alloc, void* ptr, size_t oldsize,
                                size_t size, size_t* actual_size) {
  FailAfterAlloc* self = reinterpret_cast<FailAfterAlloc*>(alloc);
  if (size > 0) {
    if (self->count >= self->limit) {
      return nullptr;
    }
    self->count++;
  }
  return upb_alloc_global.func(alloc, ptr, oldsize, size, actual_size);
}

static bool TryDecodeWithLimit(const char* json, int limit) {
  FailAfterAlloc allocator = {{&FailAfterAllocFunc}, limit, 0};
  upb_Arena* a = upb_Arena_Init(nullptr, 0, &allocator.alloc);
  if (!a) {
    return false;
  }
  upb::Status status;
  upb::DefPool defpool;
  upb_test_Box* box = upb_test_Box_new(a);
  bool ok = false;
  if (box) {
    upb::MessageDefPtr m(upb_test_Box_getmsgdef(defpool.ptr()));
    int options = 0;
    ok = upb_JsonDecode(json, strlen(json), UPB_UPCAST(box), m.ptr(),
                        defpool.ptr(), options, a, status.ptr());
  }
  upb_Arena_Free(a);
  return ok;
}

static void TestJsonAllocationFailure(const char* json) {
  int limit = 0;
  bool success = false;
  for (; limit < 1000; ++limit) {
    if (TryDecodeWithLimit(json, limit)) {
      success = true;
      break;
    }
  }
  EXPECT_TRUE(success) << "JSON failed to decode even with 1000 allocations: "
                       << json;

  for (int i = 0; i < limit; ++i) {
    TryDecodeWithLimit(json, i);
  }
}

TEST(JsonTest, AllocationFailureFieldMask) {
  TestJsonAllocationFailure(R"({"mask_val": "foo,bar,baz"})");
}

TEST(JsonTest, AllocationFailureListValue) {
  TestJsonAllocationFailure(R"({"val": [1, 2, 3]})");
}

TEST(JsonTest, AllocationFailureStruct) {
  TestJsonAllocationFailure(R"({"val": {"a": 1, "b": 2}})");
}

TEST(JsonTest, AllocationFailureAny) {
  TestJsonAllocationFailure(
      R"({"any_val": {"@type": "type.googleapis.com/google.protobuf.Value", "value": "foo"}})");
}

TEST(JsonTest, Utf8ValidationLevels) {
  upb::Arena arena;
  upb::DefPool defpool;
  const upb_MessageDef* m = upb_test_Box_getmsgdef(defpool.ptr());
  ASSERT_TRUE(m != nullptr);

  // Invalid UTF-8 sequence inside JSON string
  std::string invalid_json = "{\"name\": \"\xff\xff\"}";

  // 1. Default (options = 0): Defaults to ENFORCE (fails to parse)
  {
    upb_test_Box* box = upb_test_Box_new(arena.ptr());
    upb::Status status;
    bool ok = upb_JsonDecode(invalid_json.data(), invalid_json.size(),
                             UPB_UPCAST(box), m, defpool.ptr(), 0, arena.ptr(),
                             status.ptr());
    EXPECT_FALSE(ok);
    EXPECT_STREQ(status.error_message(), "Invalid UTF-8 in JSON input");
  }

  // 2. Explicit DISABLE: Should not fail on UTF-8 (decoding succeeds without
  // check)
  {
    upb_test_Box* box = upb_test_Box_new(arena.ptr());
    upb::Status status;
    bool ok = upb_JsonDecode(invalid_json.data(), invalid_json.size(),
                             UPB_UPCAST(box), m, defpool.ptr(),
                             upb_JsonDecode_ValidateUtf8_Disable, arena.ptr(),
                             status.ptr());
    EXPECT_TRUE(ok) << status.error_message();
  }

  // Valid UTF-8 should succeed by default
  {
    std::string valid_json = "{\"name\": \"hello world\"}";
    upb_test_Box* box = upb_test_Box_new(arena.ptr());
    upb::Status status;
    bool ok =
        upb_JsonDecode(valid_json.data(), valid_json.size(), UPB_UPCAST(box), m,
                       defpool.ptr(), 0, arena.ptr(), status.ptr());
    EXPECT_TRUE(ok) << status.error_message();
  }
}

// Valid UTC endpoints include timezone-normalized representations.
TEST(JsonTest, AcceptsTimestampBounds) {
  const struct {
    const char* json;
    int64_t seconds;
    int32_t nanos;
  } cases[] = {
      {R"("9999-12-31T23:59:59Z")", 253402300799, 0},
      {R"("9999-12-31T23:59:59.999999999Z")", 253402300799, 999999999},
      {R"("9999-12-31T22:59:59-01:00")", 253402300799, 0},
      {R"("0001-01-01T00:00:00Z")", -62135596800, 0},
      {R"("0001-01-01T01:00:00+01:00")", -62135596800, 0},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Timestamp* message =
        google_protobuf_Timestamp_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Timestamp_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    ASSERT_TRUE(upb_JsonDecode(test.json, strlen(test.json),
                               UPB_UPCAST(message), def, pool.ptr(), 0,
                               arena.ptr(), status.ptr()));
    EXPECT_TRUE(status.ok());
    EXPECT_EQ(google_protobuf_Timestamp_seconds(message), test.seconds);
    EXPECT_EQ(google_protobuf_Timestamp_nanos(message), test.nanos);
  }
}

TEST(JsonTest, RejectsTimestampOutsideNormalizedBounds) {
  for (const char* json :
       {R"("9999-12-31T23:59:59-00:01")", R"("0001-01-01T00:00:00+00:01")"}) {
    SCOPED_TRACE(json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Timestamp* message =
        google_protobuf_Timestamp_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Timestamp_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    EXPECT_FALSE(upb_JsonDecode(json, strlen(json), UPB_UPCAST(message), def,
                                pool.ptr(), 0, arena.ptr(), status.ptr()));
    EXPECT_FALSE(status.ok());
    EXPECT_NE(
        std::string(status.error_message()).find("Timestamp out of range"),
        std::string::npos);
  }
}

TEST(JsonTest, AcceptsValidTimestampCalendarAndOffsetBounds) {
  const struct {
    const char* json;
    int64_t seconds;
    int32_t nanos;
  } cases[] = {
      {R"("2000-02-29T00:00:00Z")", 951782400, 0},
      {R"("2024-02-29T00:00:00Z")", 1709164800, 0},
      {R"("1900-02-28T00:00:00Z")", -2203977600, 0},
      {R"("1970-01-01T23:59:59+23:59")", 59, 0},
      {R"("1970-01-01T00:00:00-23:59")", 86340, 0},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Timestamp* message =
        google_protobuf_Timestamp_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Timestamp_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    ASSERT_TRUE(upb_JsonDecode(test.json, strlen(test.json),
                               UPB_UPCAST(message), def, pool.ptr(), 0,
                               arena.ptr(), status.ptr()))
        << status.error_message();
    EXPECT_TRUE(status.ok());
    EXPECT_EQ(google_protobuf_Timestamp_seconds(message), test.seconds);
    EXPECT_EQ(google_protobuf_Timestamp_nanos(message), test.nanos);
  }
}

TEST(JsonTest, RejectsInvalidTimestampComponents) {
  for (const char* json : {
           R"("0000-12-31T23:59:59-01:00")",
           R"("1970-00-01T00:00:00Z")",
           R"("1970-13-01T00:00:00Z")",
           R"("1970-01-00T00:00:00Z")",
           R"("1970-01-32T00:00:00Z")",
           R"("1970-04-31T00:00:00Z")",
           R"("2001-02-29T00:00:00Z")",
           R"("1900-02-29T00:00:00Z")",
           R"("2000-02-30T00:00:00Z")",
           R"("1970-01-01T24:00:00Z")",
           R"("1970-01-01T00:60:00Z")",
           R"("1970-01-01T00:00:60Z")",
           R"("1970-01-01T00:00:00+24:00")",
           R"("1970-01-01T00:00:00-24:00")",
           R"("1970-01-01T00:00:00+00:60")",
           R"("1970-01-01T00:00:00-00:60")",
           R"("1970-01-01T00:00:00.Z")",
       }) {
    SCOPED_TRACE(json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Timestamp* message =
        google_protobuf_Timestamp_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Timestamp_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    EXPECT_FALSE(upb_JsonDecode(json, strlen(json), UPB_UPCAST(message), def,
                                pool.ptr(), 0, arena.ptr(), status.ptr()));
    EXPECT_FALSE(status.ok());
  }
}

TEST(JsonTest, AcceptsValidDuration) {
  const struct {
    const char* json;
    int64_t seconds;
    int32_t nanos;
  } cases[] = {
      {R"("0s")", 0, 0},
      {R"("-0s")", 0, 0},
      {R"("0.5s")", 0, 500000000},
      {R"("-0.5s")", 0, -500000000},
      {R"("3.000000001s")", 3, 1},
      {R"("-315576000000s")", -315576000000, 0},
      {R"("315576000000s")", 315576000000, 0},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Duration* message =
        google_protobuf_Duration_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Duration_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    ASSERT_TRUE(upb_JsonDecode(test.json, strlen(test.json),
                               UPB_UPCAST(message), def, pool.ptr(), 0,
                               arena.ptr(), status.ptr()))
        << status.error_message();
    EXPECT_TRUE(status.ok());
    EXPECT_EQ(google_protobuf_Duration_seconds(message), test.seconds);
    EXPECT_EQ(google_protobuf_Duration_nanos(message), test.nanos);
  }
}

TEST(JsonTest, RejectsInvalidDuration) {
  for (const char* json : {
           R"("s")",
           R"("-s")",
           R"(".5s")",
           R"("-.5s")",
           R"("1.s")",
           R"("+1s")",
           R"("")",
       }) {
    SCOPED_TRACE(json);
    upb::Arena arena;
    upb::DefPool pool;
    upb::Status status;
    google_protobuf_Duration* message =
        google_protobuf_Duration_new(arena.ptr());
    const upb_MessageDef* def = google_protobuf_Duration_getmsgdef(pool.ptr());
    ASSERT_NE(message, nullptr);
    ASSERT_NE(def, nullptr);
    EXPECT_FALSE(upb_JsonDecode(json, strlen(json), UPB_UPCAST(message), def,
                                pool.ptr(), 0, arena.ptr(), status.ptr()));
    EXPECT_FALSE(status.ok());
  }
}

namespace {

void AddField(google_protobuf_DescriptorProto* msg, upb_Arena* arena, const char* name,
              int32_t label, int32_t type, const char* type_name = nullptr) {
  google_protobuf_FieldDescriptorProto* f = google_protobuf_DescriptorProto_add_field(msg, arena);
  google_protobuf_FieldDescriptorProto_set_name(f, upb_StringView_FromString(name));
  google_protobuf_FieldDescriptorProto_set_number(f, 1);
  google_protobuf_FieldDescriptorProto_set_label(f, label);
  google_protobuf_FieldDescriptorProto_set_type(f, type);
  if (type_name != nullptr) {
    google_protobuf_FieldDescriptorProto_set_type_name(
        f, upb_StringView_FromString(type_name));
  }
}

TEST(JsonTest, NonCanonicalWellKnownTypesRoundTripAsRegularMessages) {
  upb::Arena arena;
  upb::DefPool pool;
  upb::Status status;

  google_protobuf_FileDescriptorProto* file =
      google_protobuf_FileDescriptorProto_new(arena.ptr());
  google_protobuf_FileDescriptorProto_set_name(file, upb_StringView_FromString("f"));
  google_protobuf_FileDescriptorProto_set_package(
      file, upb_StringView_FromString("google.protobuf"));
  google_protobuf_FileDescriptorProto_set_syntax(file,
                                        upb_StringView_FromString("proto3"));

  // Non-canonical Value (singular string field 1 instead of 6-arm kind oneof)
  // paired with a canonical ListValue (repeated Value values = 1).
  google_protobuf_DescriptorProto* val_m =
      google_protobuf_FileDescriptorProto_add_message_type(file, arena.ptr());
  google_protobuf_DescriptorProto_set_name(val_m, upb_StringView_FromString("Value"));
  AddField(val_m, arena.ptr(), "x", google_protobuf_FieldDescriptorProto_LABEL_OPTIONAL,
           google_protobuf_FieldDescriptorProto_TYPE_STRING);

  google_protobuf_DescriptorProto* list_m =
      google_protobuf_FileDescriptorProto_add_message_type(file, arena.ptr());
  google_protobuf_DescriptorProto_set_name(list_m,
                                  upb_StringView_FromString("ListValue"));
  AddField(list_m, arena.ptr(), "values",
           google_protobuf_FieldDescriptorProto_LABEL_REPEATED,
           google_protobuf_FieldDescriptorProto_TYPE_MESSAGE, ".google.protobuf.Value");

  ASSERT_NE(upb_DefPool_AddFile(pool.ptr(), file, status.ptr()), nullptr)
      << status.error_message();

  const upb_MessageDef* v_def =
      upb_DefPool_FindMessageByName(pool.ptr(), "google.protobuf.Value");
  const upb_MessageDef* l_def =
      upb_DefPool_FindMessageByName(pool.ptr(), "google.protobuf.ListValue");
  EXPECT_EQ(upb_MessageDef_WellKnownType(v_def), kUpb_WellKnown_Unspecified);
  EXPECT_EQ(upb_MessageDef_WellKnownType(l_def), kUpb_WellKnown_ListValue);

  const upb_MiniTable* mt = upb_MessageDef_MiniTable(l_def);
  EXPECT_FALSE(upb_JsonDecode("[1]", 3, upb_Message_New(mt, arena.ptr()), l_def,
                              pool.ptr(), 0, arena.ptr(), status.ptr()));
  status.Clear();
  upb_Message* msg = upb_Message_New(mt, arena.ptr());
  static constexpr char kJson[] = R"([{"x":"ok"}])";
  ASSERT_TRUE(upb_JsonDecode(kJson, strlen(kJson), msg, l_def, pool.ptr(), 0,
                             arena.ptr(), status.ptr()))
      << status.error_message();
  char buf[64];
  ASSERT_EQ(
      upb_JsonEncode(msg, l_def, pool.ptr(), 0, buf, sizeof(buf), status.ptr()),
      strlen(kJson))
      << status.error_message();
  EXPECT_STREQ(buf, kJson);
}

}  // namespace
