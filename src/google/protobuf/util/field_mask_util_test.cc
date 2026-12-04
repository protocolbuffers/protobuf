// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/util/field_mask_util.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "google/protobuf/field_mask.pb.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/base/log_severity.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/test_textproto.h"
#include "google/protobuf/test_util.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/util/field_mask_util.h"
#include "google/protobuf/util/field_mask_util_test.pb.h"


namespace google {
namespace protobuf {
namespace util {

class SnakeCaseCamelCaseTest : public ::testing::Test {
 protected:
  std::string SnakeCaseToCamelCase(const std::string& input) {
    std::string output;
    if (FieldMaskUtil::SnakeCaseToCamelCase(input, &output)) {
      return output;
    } else {
      return "#FAIL#";
    }
  }

  std::string CamelCaseToSnakeCase(const std::string& input) {
    std::string output;
    if (FieldMaskUtil::CamelCaseToSnakeCase(input, &output)) {
      return output;
    } else {
      return "#FAIL#";
    }
  }
};

namespace {

TEST_F(SnakeCaseCamelCaseTest, SnakeToCamel) {
  EXPECT_EQ("fooBar", SnakeCaseToCamelCase("foo_bar"));
  EXPECT_EQ("FooBar", SnakeCaseToCamelCase("_foo_bar"));
  EXPECT_EQ("foo3Bar", SnakeCaseToCamelCase("foo3_bar"));
  // No uppercase letter is allowed.
  EXPECT_EQ("#FAIL#", SnakeCaseToCamelCase("Foo"));
  // Any character after a "_" must be a lowercase letter.
  //   1. "_" cannot be followed by another "_".
  //   2. "_" cannot be followed by a digit.
  //   3. "_" cannot appear as the last character.
  EXPECT_EQ("#FAIL#", SnakeCaseToCamelCase("foo__bar"));
  EXPECT_EQ("#FAIL#", SnakeCaseToCamelCase("foo_3bar"));
  EXPECT_EQ("#FAIL#", SnakeCaseToCamelCase("foo_bar_"));
}

TEST_F(SnakeCaseCamelCaseTest, CamelToSnake) {
  EXPECT_EQ("foo_bar", CamelCaseToSnakeCase("fooBar"));
  EXPECT_EQ("_foo_bar", CamelCaseToSnakeCase("FooBar"));
  EXPECT_EQ("foo3_bar", CamelCaseToSnakeCase("foo3Bar"));
  // "_"s are not allowed.
  EXPECT_EQ("#FAIL#", CamelCaseToSnakeCase("foo_bar"));
}

TEST_F(SnakeCaseCamelCaseTest, RoundTripTest) {
  // Enumerates all possible snake_case names and test that converting it to
  // camelCase and then to snake_case again will yield the original name.
  std::string name = "___abc123";
  std::sort(name.begin(), name.end());
  do {
    std::string camelName = SnakeCaseToCamelCase(name);
    if (camelName != "#FAIL#") {
      EXPECT_EQ(name, CamelCaseToSnakeCase(camelName));
    }
  } while (std::next_permutation(name.begin(), name.end()));

  // Enumerates all possible camelCase names and test that converting it to
  // snake_case and then to camelCase again will yield the original name.
  name = "abcABC123";
  std::sort(name.begin(), name.end());
  do {
    std::string camelName = CamelCaseToSnakeCase(name);
    if (camelName != "#FAIL#") {
      EXPECT_EQ(name, SnakeCaseToCamelCase(camelName));
    }
  } while (std::next_permutation(name.begin(), name.end()));
}

using google::protobuf::FieldMask;
using proto2_unittest::NestedTestAllTypes;
using proto2_unittest::TestAllTypes;
using proto2_unittest::TestRequired;
using proto2_unittest::TestRequiredMessage;
using third_party_protobuf_util::TestTrimMessageRepeatedField;

TEST(FieldMaskUtilTest, StringFormat) {
  FieldMask mask;
  EXPECT_EQ("", FieldMaskUtil::ToString(mask));
  mask.add_paths("foo_bar");
  EXPECT_EQ("foo_bar", FieldMaskUtil::ToString(mask));
  mask.add_paths("baz_quz");
  EXPECT_EQ("foo_bar,baz_quz", FieldMaskUtil::ToString(mask));

  FieldMaskUtil::FromString("", &mask);
  EXPECT_EQ(0, mask.paths_size());
  FieldMaskUtil::FromString("fooBar", &mask);
  EXPECT_EQ(1, mask.paths_size());
  EXPECT_EQ("fooBar", mask.paths(0));
  FieldMaskUtil::FromString("fooBar,bazQuz", &mask);
  EXPECT_EQ(2, mask.paths_size());
  EXPECT_EQ("fooBar", mask.paths(0));
  EXPECT_EQ("bazQuz", mask.paths(1));
  FieldMaskUtil::FromString(",fooBar,,bazQuz,", &mask);
  EXPECT_EQ(2, mask.paths_size());
  EXPECT_EQ("fooBar", mask.paths(0));
  EXPECT_EQ("bazQuz", mask.paths(1));
}

TEST(FieldMaskUtilTest, JsonStringFormat) {
  FieldMask mask;
  std::string value;
  EXPECT_TRUE(FieldMaskUtil::ToJsonString(mask, &value));
  EXPECT_EQ("", value);
  mask.add_paths("foo_bar");
  EXPECT_TRUE(FieldMaskUtil::ToJsonString(mask, &value));
  EXPECT_EQ("fooBar", value);
  mask.add_paths("bar_quz");
  EXPECT_TRUE(FieldMaskUtil::ToJsonString(mask, &value));
  EXPECT_EQ("fooBar,barQuz", value);

  FieldMaskUtil::FromJsonString("", &mask);
  EXPECT_EQ(0, mask.paths_size());
  FieldMaskUtil::FromJsonString("fooBar", &mask);
  EXPECT_EQ(1, mask.paths_size());
  EXPECT_EQ("foo_bar", mask.paths(0));
  FieldMaskUtil::FromJsonString("fooBar,bazQuz", &mask);
  EXPECT_EQ(2, mask.paths_size());
  EXPECT_EQ("foo_bar", mask.paths(0));
  EXPECT_EQ("baz_quz", mask.paths(1));
  EXPECT_TRUE(FieldMaskUtil::FromJsonString(",fooBar,,bazQuz,", &mask));
  EXPECT_EQ(2, mask.paths_size());
  EXPECT_EQ("foo_bar", mask.paths(0));
  EXPECT_EQ("baz_quz", mask.paths(1));
  EXPECT_FALSE(FieldMaskUtil::FromJsonString("foo_bar", &mask));
}

TEST(FieldMaskUtilTest, ToJsonStringRejectsInvalidCharacters) {
  FieldMask mask;
  std::string value;
  mask.add_paths("foo_bar");
  mask.add_paths("a1.b2");
  mask.add_paths("*");
  mask.add_paths("foo.*.bar_baz");
  EXPECT_TRUE(FieldMaskUtil::ToJsonString(mask, &value));
  EXPECT_EQ("fooBar,a1.b2,*,foo.*.barBaz", value);

  for (absl::string_view bad_path :
       {absl::string_view("a\"b"), absl::string_view("a\\b"),
        absl::string_view("a\nb"), absl::string_view("a\0b", 3),
        absl::string_view("a\x7f"), absl::string_view("a<b"),
        absl::string_view("a>b"), absl::string_view("a&b"),
        absl::string_view("a{b"), absl::string_view("a}b"),
        absl::string_view("a:b"), absl::string_view("a[b"),
        absl::string_view("a]b"), absl::string_view("a b"),
        absl::string_view("a,b"), absl::string_view("a\x80"),
        absl::string_view("Foo")}) {
    mask.Clear();
    mask.add_paths("foo_bar");
    mask.add_paths(std::string(bad_path));
    value = "stale";
    EXPECT_FALSE(FieldMaskUtil::ToJsonString(mask, &value)) << bad_path;
    EXPECT_TRUE(value.empty()) << bad_path;
  }
}

TEST(FieldMaskUtilTest, FromFieldNumbers) {
  FieldMask mask;
  std::vector<int64_t> field_numbers = {
      TestAllTypes::kOptionalInt64FieldNumber,
      TestAllTypes::kOptionalBoolFieldNumber,
      TestAllTypes::kRepeatedStringFieldNumber,
  };
  FieldMaskUtil::FromFieldNumbers<TestAllTypes>(field_numbers, &mask);
  ASSERT_EQ(3, mask.paths_size());
  EXPECT_EQ("optional_int64", mask.paths(0));
  EXPECT_EQ("optional_bool", mask.paths(1));
  EXPECT_EQ("repeated_string", mask.paths(2));
}

TEST(FieldMaskUtilTest, GetFieldDescriptors) {
  std::vector<const FieldDescriptor*> field_descriptors;
  EXPECT_TRUE(FieldMaskUtil::GetFieldDescriptors(
      TestAllTypes::descriptor(), "optional_int32", &field_descriptors));
  EXPECT_EQ(1, field_descriptors.size());
  EXPECT_EQ("optional_int32", field_descriptors[0]->name());
  EXPECT_FALSE(FieldMaskUtil::GetFieldDescriptors(
      TestAllTypes::descriptor(), "optional_nonexist", nullptr));
  EXPECT_TRUE(FieldMaskUtil::GetFieldDescriptors(TestAllTypes::descriptor(),
                                                 "optional_nested_message.bb",
                                                 &field_descriptors));
  EXPECT_EQ(2, field_descriptors.size());
  EXPECT_EQ("optional_nested_message", field_descriptors[0]->name());
  EXPECT_EQ("bb", field_descriptors[1]->name());
  EXPECT_FALSE(FieldMaskUtil::GetFieldDescriptors(
      TestAllTypes::descriptor(), "optional_nested_message.nonexist", nullptr));
  // FieldMask cannot be used to specify sub-fields of a repeated message.
  EXPECT_FALSE(FieldMaskUtil::GetFieldDescriptors(
      TestAllTypes::descriptor(), "repeated_nested_message.bb", nullptr));
}

TEST(FieldMaskUtilTest, TestIsValidPath) {
  EXPECT_TRUE(FieldMaskUtil::IsValidPath<TestAllTypes>("optional_int32"));
  EXPECT_FALSE(FieldMaskUtil::IsValidPath<TestAllTypes>("optional_nonexist"));
  EXPECT_TRUE(
      FieldMaskUtil::IsValidPath<TestAllTypes>("optional_nested_message.bb"));
  EXPECT_FALSE(FieldMaskUtil::IsValidPath<TestAllTypes>(
      "optional_nested_message.nonexist"));
  // FieldMask cannot be used to specify sub-fields of a repeated message.
  EXPECT_FALSE(
      FieldMaskUtil::IsValidPath<TestAllTypes>("repeated_nested_message.bb"));
}

TEST(FieldMaskUtilTest, TestIsValidFieldMask) {
  FieldMask mask;
  FieldMaskUtil::FromString("optional_int32,optional_nested_message.bb", &mask);
  EXPECT_TRUE(FieldMaskUtil::IsValidFieldMask<TestAllTypes>(mask));

  FieldMaskUtil::FromString(
      "optional_int32,optional_nested_message.bb,optional_nonexist", &mask);
  EXPECT_FALSE(FieldMaskUtil::IsValidFieldMask<TestAllTypes>(mask));
}

TEST(FieldMaskUtilTest, TestGetFieldMaskForAllFields) {
  FieldMask mask;
  mask = FieldMaskUtil::GetFieldMaskForAllFields<TestAllTypes::NestedMessage>();
  EXPECT_EQ(1, mask.paths_size());
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("bb", mask));

  mask = FieldMaskUtil::GetFieldMaskForAllFields<TestAllTypes>();
  EXPECT_EQ(80, mask.paths_size());
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_int32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_int64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_uint32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_uint64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_sint32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_sint64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_fixed32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_fixed64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_sfixed32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_sfixed64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_float", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_double", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_bool", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_string", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_bytes", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("optional_nested_message", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("optional_foreign_message", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("optional_import_message", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_nested_enum", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_foreign_enum", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("optional_import_enum", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_int32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_int64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_uint32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_uint64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_sint32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_sint64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_fixed32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_fixed64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_sfixed32", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_sfixed64", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_float", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_double", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_bool", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_string", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_bytes", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("repeated_nested_message", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("repeated_foreign_message", mask));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("repeated_import_message", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_nested_enum", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_foreign_enum", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("repeated_import_enum", mask));
}

TEST(FieldMaskUtilTest, TestToCanonicalForm) {
  FieldMask in, out;
  // Paths will be sorted.
  FieldMaskUtil::FromString("baz.quz,bar,foo", &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("bar,baz.quz,foo", FieldMaskUtil::ToString(out));
  // Duplicated paths will be removed.
  FieldMaskUtil::FromString("foo,bar,foo", &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("bar,foo", FieldMaskUtil::ToString(out));
  // Sub-paths of other paths will be removed.
  FieldMaskUtil::FromString("foo.b1,bar.b1,foo.b2,bar", &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("bar,foo.b1,foo.b2", FieldMaskUtil::ToString(out));

  // Test more deeply nested cases.
  FieldMaskUtil::FromString(
      "foo.bar.baz1,"
      "foo.bar.baz2.quz,"
      "foo.bar.baz2",
      &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("foo.bar.baz1,foo.bar.baz2", FieldMaskUtil::ToString(out));
  FieldMaskUtil::FromString(
      "foo.bar.baz1,"
      "foo.bar.baz2,"
      "foo.bar.baz2.quz",
      &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("foo.bar.baz1,foo.bar.baz2", FieldMaskUtil::ToString(out));
  FieldMaskUtil::FromString(
      "foo.bar.baz1,"
      "foo.bar.baz2,"
      "foo.bar.baz2.quz,"
      "foo.bar",
      &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("foo.bar", FieldMaskUtil::ToString(out));
  FieldMaskUtil::FromString(
      "foo.bar.baz1,"
      "foo.bar.baz2,"
      "foo.bar.baz2.quz,"
      "foo",
      &in);
  FieldMaskUtil::ToCanonicalForm(in, &out);
  EXPECT_EQ("foo", FieldMaskUtil::ToString(out));
}

TEST(FieldMaskUtilTest, TestUnion) {
  FieldMask mask1, mask2, out;
  // Test cases without overlapping.
  FieldMaskUtil::FromString("foo,baz", &mask1);
  FieldMaskUtil::FromString("bar,quz", &mask2);
  FieldMaskUtil::Union(mask1, mask2, &out);
  EXPECT_EQ("bar,baz,foo,quz", FieldMaskUtil::ToString(out));
  // Overlap with duplicated paths.
  FieldMaskUtil::FromString("foo,baz.bb", &mask1);
  FieldMaskUtil::FromString("baz.bb,quz", &mask2);
  FieldMaskUtil::Union(mask1, mask2, &out);
  EXPECT_EQ("baz.bb,foo,quz", FieldMaskUtil::ToString(out));
  // Overlap with paths covering some other paths.
  FieldMaskUtil::FromString("foo.bar.baz,quz", &mask1);
  FieldMaskUtil::FromString("foo.bar,bar", &mask2);
  FieldMaskUtil::Union(mask1, mask2, &out);
  EXPECT_EQ("bar,foo.bar,quz", FieldMaskUtil::ToString(out));
}

TEST(FieldMaskUtilTest, TestIntersect) {
  FieldMask mask1, mask2, out;
  // Test cases without overlapping.
  FieldMaskUtil::FromString("foo,baz", &mask1);
  FieldMaskUtil::FromString("bar,quz", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("", FieldMaskUtil::ToString(out));
  // Overlap with duplicated paths.
  FieldMaskUtil::FromString("foo,baz.bb", &mask1);
  FieldMaskUtil::FromString("baz.bb,quz", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("baz.bb", FieldMaskUtil::ToString(out));
  // Overlap with paths covering some other paths.
  FieldMaskUtil::FromString("foo.bar.baz,quz", &mask1);
  FieldMaskUtil::FromString("foo.bar,bar", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(out));
  FieldMaskUtil::FromString("foo.bar.baz,foo.bar.quz,foo.qux,quz", &mask1);
  FieldMaskUtil::FromString("foo.bar,bar", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("foo.bar.baz,foo.bar.quz", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("foo.bar.baz,foo.bar.quz", FieldMaskUtil::ToString(out));
  // Overlap with duplicate and nested prefixes in mask2.
  FieldMaskUtil::FromString("foo.bar.baz,foo.bar.quz,quz", &mask1);
  FieldMaskUtil::FromString("foo.bar,foo.bar,foo.bar.baz,foo", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("foo.bar.baz,foo.bar.quz", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("foo.bar.baz,foo.bar.quz", FieldMaskUtil::ToString(out));
  // Overlap across multi-level branching trees with matching and non-matching
  // siblings.
  FieldMaskUtil::FromString("a.b.c,a.b.d,a.e.f,a.e.g,h", &mask1);
  FieldMaskUtil::FromString("a.b.d,a.b.x,a.e.g,a.e.y,i", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("a.b.d,a.e.g", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("a.b.d,a.e.g", FieldMaskUtil::ToString(out));
  // Intersect with empty mask.
  mask1.Clear();
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("", FieldMaskUtil::ToString(out));
  // Intersect with masks containing empty paths alongside non-empty paths.
  mask1.Clear();
  mask1.add_paths("");
  mask1.add_paths("foo.bar");
  mask2.Clear();
  mask2.add_paths("");
  mask2.add_paths("foo.bar.baz");
  mask2.add_paths("quz");
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(out));
  // Intersect when out aliases mask1 or mask2.
  FieldMaskUtil::FromString("foo.bar.baz,quz", &mask1);
  FieldMaskUtil::FromString("foo.bar,bar", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &mask1);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(mask1));
  FieldMaskUtil::FromString("foo.bar.baz,quz", &mask1);
  FieldMaskUtil::Intersect(mask1, mask2, &mask2);
  EXPECT_EQ("foo.bar.baz", FieldMaskUtil::ToString(mask2));
  // Intersect with malformed dotted paths.
  FieldMaskUtil::FromString(".,..,.a,a.", &mask1);
  FieldMaskUtil::Intersect(mask1, mask1, &out);
  EXPECT_EQ("a,a.", FieldMaskUtil::ToString(out));
  FieldMaskUtil::FromString("a..b", &mask1);
  FieldMaskUtil::FromString("a", &mask2);
  FieldMaskUtil::Intersect(mask1, mask2, &out);
  EXPECT_EQ("a..b", FieldMaskUtil::ToString(out));
  FieldMaskUtil::Intersect(mask2, mask1, &out);
  EXPECT_EQ("a..b", FieldMaskUtil::ToString(out));
}

TEST(FieldMaskUtilTest, TestSubtract) {
  FieldMask mask1, mask2, out;
  // Normal case.
  FieldMaskUtil::FromString(
      "optional_int32,optional_uint64,optional_nested_message,optional_foreign_"
      "message,repeated_int32,repeated_foreign_message,repeated_nested_message."
      "bb",
      &mask1);

  FieldMaskUtil::FromString(
      "optional_int32,optional_nested_message.bb,optional_foreign_message.c,"
      "repeated_int32,repeated_nested_message.bb,repeated_foreign_message.f,"
      "repeated_foreign_message.d,repeated_nested_message.bb,repeated_uint32",
      &mask2);

  EXPECT_TRUE(FieldMaskUtil::Subtract<TestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ(
      "optional_foreign_message.d,optional_uint64,repeated_foreign_message.c",
      FieldMaskUtil::ToString(out));

  // mask1 is empty.
  FieldMaskUtil::FromString("", &mask1);
  EXPECT_TRUE(FieldMaskUtil::Subtract<TestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  // mask1 is "optional_nested_message" and mask2 is
  // "optional_nested_message.nonexist_field".
  FieldMaskUtil::FromString("optional_nested_message", &mask1);
  FieldMaskUtil::FromString("optional_nested_message.nonexist_field", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<TestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("optional_nested_message", FieldMaskUtil::ToString(out));

  // Recursive message with a multi-level invalid path does not expand or
  // modify the wildcard leaf.
  FieldMaskUtil::FromString("child", &mask1);
  FieldMaskUtil::FromString("child.child.child.nonexist_field", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("child", FieldMaskUtil::ToString(out));

  // Multi-level invalid path whose intermediate segment is a non-message field
  // does not expand or modify the wildcard leaf.
  FieldMaskUtil::FromString("child", &mask1);
  FieldMaskUtil::FromString("child.payload.optional_int32.nonexist_field",
                            &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("child", FieldMaskUtil::ToString(out));

  // Recursive message with a multi-level valid path expands each wildcard
  // level and removes only the target sub-path.
  FieldMaskUtil::FromString("child", &mask1);
  FieldMaskUtil::FromString("child.child.payload", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ(
      "child.child.child,child.child.eager_child,child.child.lazy_child,"
      "child.child.repeated_child,child.eager_child,child.lazy_child,"
      "child.payload,child.repeated_child",
      FieldMaskUtil::ToString(out));

  // Multi-level path across distinct message types expands each level with the
  // corresponding message descriptor and removes only the target leaf.
  FieldMaskUtil::FromString("child", &mask1);
  FieldMaskUtil::FromString("child.payload.optional_foreign_message.c", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(mask1, mask2, &out));
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask(
      "child.payload.optional_foreign_message.c", out));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask(
      "child.payload.optional_foreign_message.d", out));
  EXPECT_TRUE(
      FieldMaskUtil::IsPathInFieldMask("child.payload.optional_int32", out));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("child.child", out));

  // Invalid path after transitioning across distinct message types does not
  // expand or modify the wildcard leaf.
  FieldMaskUtil::FromString("child", &mask1);
  FieldMaskUtil::FromString(
      "child.payload.optional_foreign_message.nonexist_field", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("child", FieldMaskUtil::ToString(out));

  // mask1 is "optional_nested_message" and mask2 is
  // "optional_nested_message".
  FieldMaskUtil::FromString("optional_nested_message", &mask1);
  FieldMaskUtil::FromString("optional_nested_message", &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<TestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  // Regression test for b/72727550
  FieldMaskUtil::FromString("optional_foreign_message.c", &mask1);
  FieldMaskUtil::FromString("optional_foreign_message,optional_nested_message",
                            &mask2);
  EXPECT_TRUE(FieldMaskUtil::Subtract<TestAllTypes>(mask1, mask2, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));
}

std::string MakeRepeatedChildPath(int depth) {
  std::string path = "child";
  for (int i = 1; i < depth; ++i) {
    path += ".child";
  }
  return path;
}

TEST(FieldMaskUtilTest, SubtractExpansionDepthLimit) {
  using ::testing::Contains;

  const int field_count = NestedTestAllTypes::descriptor()->field_count();
  const std::string depth_99 = MakeRepeatedChildPath(99);
  const std::string depth_100 = MakeRepeatedChildPath(100);
  const std::string depth_101 = MakeRepeatedChildPath(101);

  FieldMask root_mask, mask2, out;
  FieldMaskUtil::FromString("child", &root_mask);

  // Depth 100 expands the wildcard leaf normally (99 expansion levels).
  FieldMaskUtil::FromString(depth_100, &mask2);
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ(99 * (field_count - 1), out.paths_size());
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask(depth_100, out));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask(depth_99 + ".payload", out));

  // Depth 101 refuses to expand the wildcard leaf atomically (no partial
  // expansion) and returns false.
  FieldMaskUtil::FromString(depth_101, &mask2);
  EXPECT_FALSE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ("child", FieldMaskUtil::ToString(out));

  // When an over-deep path appears alongside normal paths, Subtract continues
  // processing the remaining paths best-effort while returning false.
  mask2.Clear();
  mask2.add_paths("child.payload");
  mask2.add_paths(depth_101);
  mask2.add_paths("child.eager_child");
  EXPECT_FALSE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ("child.child,child.lazy_child,child.repeated_child",
            FieldMaskUtil::ToString(out));

  // Chaining a depth-100 subtraction with a depth-101 subtraction cannot bypass
  // the total-depth limit.
  const std::string depth_100_payload = depth_99 + ".payload";
  const std::string depth_101_payload = depth_100 + ".payload";
  mask2.Clear();
  mask2.add_paths(depth_100_payload);
  mask2.add_paths(depth_101_payload);
  EXPECT_FALSE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ(99 * (field_count - 1), out.paths_size());
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask(depth_100_payload, out));
  EXPECT_THAT(out.paths(), Contains(depth_100));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask(depth_101_payload, out));

  // Explicit paths deeper than 100 still support exact and ancestor removal,
  // but do not expand when subtracting a deeper child.
  FieldMask explicit_deep;
  explicit_deep.add_paths(depth_101);
  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(explicit_deep,
                                                          explicit_deep, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  EXPECT_TRUE(FieldMaskUtil::Subtract<NestedTestAllTypes>(explicit_deep,
                                                          root_mask, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  FieldMask deeper_child;
  deeper_child.add_paths(depth_101 + ".payload");
  EXPECT_FALSE(FieldMaskUtil::Subtract<NestedTestAllTypes>(explicit_deep,
                                                           deeper_child, &out));
  EXPECT_EQ(depth_101, FieldMaskUtil::ToString(out));

  // Subtract is order-independent when a shallower path in mask2 covers an
  // over-deep path.
  mask2.Clear();
  mask2.add_paths(depth_101);
  mask2.add_paths("child");
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  mask2.Clear();
  mask2.add_paths("child");
  mask2.add_paths(depth_101);
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ("", FieldMaskUtil::ToString(out));

  mask2.Clear();
  mask2.add_paths(depth_101);
  mask2.add_paths("child.child");
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ(
      "child.eager_child,child.lazy_child,child.payload,"
      "child.repeated_child",
      FieldMaskUtil::ToString(out));

  mask2.Clear();
  mask2.add_paths("child.child");
  mask2.add_paths(depth_101);
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ(
      "child.eager_child,child.lazy_child,child.payload,"
      "child.repeated_child",
      FieldMaskUtil::ToString(out));

  // Malformed leading-dot paths in mask2 are ignored rather than stripped into
  // valid field names during canonicalization.
  mask2.Clear();
  mask2.add_paths(".child");
  mask2.add_paths("..child");
  EXPECT_TRUE(
      FieldMaskUtil::Subtract<NestedTestAllTypes>(root_mask, mask2, &out));
  EXPECT_EQ("child", FieldMaskUtil::ToString(out));
}

TEST(FieldMaskUtilTest, TestIspathInFieldMask) {
  FieldMask mask;
  FieldMaskUtil::FromString("foo.bar", &mask);
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask("", mask));
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask("foo", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("foo.bar", mask));
  EXPECT_TRUE(FieldMaskUtil::IsPathInFieldMask("foo.bar.baz", mask));
  EXPECT_FALSE(FieldMaskUtil::IsPathInFieldMask("foo.bar0.baz", mask));
}

TEST(FieldMaskUtilTest, MergeMessage) {
  TestAllTypes src, dst;
  TestUtil::SetAllFields(&src);
  FieldMaskUtil::MergeOptions options;

#define TEST_MERGE_ONE_PRIMITIVE_FIELD(field_name)           \
  {                                                          \
    TestAllTypes tmp;                                        \
    tmp.set_##field_name(src.field_name());                  \
    FieldMask mask;                                          \
    mask.add_paths(#field_name);                             \
    dst.Clear();                                             \
    FieldMaskUtil::MergeMessageTo(src, mask, options, &dst); \
    EXPECT_EQ(tmp.DebugString(), dst.DebugString());         \
    src.clear_##field_name();                                \
    tmp.clear_##field_name();                                \
    FieldMaskUtil::MergeMessageTo(src, mask, options, &dst); \
    EXPECT_EQ(tmp.DebugString(), dst.DebugString());         \
  }
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_int32)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_int64)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_uint32)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_uint64)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_sint32)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_sint64)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_fixed32)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_fixed64)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_sfixed32)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_sfixed64)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_float)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_double)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_bool)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_string)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_bytes)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_nested_enum)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_foreign_enum)
  TEST_MERGE_ONE_PRIMITIVE_FIELD(optional_import_enum)
#undef TEST_MERGE_ONE_PRIMITIVE_FIELD

#define TEST_MERGE_ONE_FIELD(field_name)                     \
  {                                                          \
    TestAllTypes tmp;                                        \
    *tmp.mutable_##field_name() = src.field_name();          \
    FieldMask mask;                                          \
    mask.add_paths(#field_name);                             \
    dst.Clear();                                             \
    FieldMaskUtil::MergeMessageTo(src, mask, options, &dst); \
    EXPECT_EQ(tmp.DebugString(), dst.DebugString());         \
  }
  TEST_MERGE_ONE_FIELD(optional_nested_message)
  TEST_MERGE_ONE_FIELD(optional_foreign_message)
  TEST_MERGE_ONE_FIELD(optional_import_message)

  TEST_MERGE_ONE_FIELD(repeated_int32)
  TEST_MERGE_ONE_FIELD(repeated_int64)
  TEST_MERGE_ONE_FIELD(repeated_uint32)
  TEST_MERGE_ONE_FIELD(repeated_uint64)
  TEST_MERGE_ONE_FIELD(repeated_sint32)
  TEST_MERGE_ONE_FIELD(repeated_sint64)
  TEST_MERGE_ONE_FIELD(repeated_fixed32)
  TEST_MERGE_ONE_FIELD(repeated_fixed64)
  TEST_MERGE_ONE_FIELD(repeated_sfixed32)
  TEST_MERGE_ONE_FIELD(repeated_sfixed64)
  TEST_MERGE_ONE_FIELD(repeated_float)
  TEST_MERGE_ONE_FIELD(repeated_double)
  TEST_MERGE_ONE_FIELD(repeated_bool)
  TEST_MERGE_ONE_FIELD(repeated_string)
  TEST_MERGE_ONE_FIELD(repeated_bytes)
  TEST_MERGE_ONE_FIELD(repeated_nested_message)
  TEST_MERGE_ONE_FIELD(repeated_foreign_message)
  TEST_MERGE_ONE_FIELD(repeated_import_message)
  TEST_MERGE_ONE_FIELD(repeated_nested_enum)
  TEST_MERGE_ONE_FIELD(repeated_foreign_enum)
  TEST_MERGE_ONE_FIELD(repeated_import_enum)
#undef TEST_MERGE_ONE_FIELD

  // Test merge nested fields.
  NestedTestAllTypes nested_src, nested_dst;
  nested_src.mutable_child()->mutable_payload()->set_optional_int32(1234);
  nested_src.mutable_child()
      ->mutable_child()
      ->mutable_payload()
      ->set_optional_int32(5678);
  FieldMask mask;
  FieldMaskUtil::FromString("child.payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(1234, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(0, nested_dst.child().child().payload().optional_int32());

  FieldMaskUtil::FromString("child.child.payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(1234, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(5678, nested_dst.child().child().payload().optional_int32());

  nested_dst.Clear();
  FieldMaskUtil::FromString("child.child.payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(0, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(5678, nested_dst.child().child().payload().optional_int32());

  nested_dst.Clear();
  FieldMaskUtil::FromString("child", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(1234, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(5678, nested_dst.child().child().payload().optional_int32());

  // Test MergeOptions.

  nested_dst.Clear();
  nested_dst.mutable_child()->mutable_payload()->set_optional_int64(4321);
  // Message fields will be merged by default.
  FieldMaskUtil::FromString("child.payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(1234, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(4321, nested_dst.child().payload().optional_int64());
  // Change the behavior to replace message fields.
  options.set_replace_message_fields(true);
  FieldMaskUtil::FromString("child.payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_EQ(1234, nested_dst.child().payload().optional_int32());
  EXPECT_EQ(0, nested_dst.child().payload().optional_int64());

  // By default, fields missing in source are not cleared in destination.
  options.set_replace_message_fields(false);
  nested_dst.mutable_payload();
  EXPECT_TRUE(nested_dst.has_payload());
  FieldMaskUtil::FromString("payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_TRUE(nested_dst.has_payload());
  // But they are cleared when replacing message fields.
  options.set_replace_message_fields(true);
  nested_dst.Clear();
  nested_dst.mutable_payload();
  FieldMaskUtil::FromString("payload", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  EXPECT_FALSE(nested_dst.has_payload());

  nested_src.mutable_payload()->add_repeated_int32(1234);
  nested_dst.mutable_payload()->add_repeated_int32(5678);
  // Repeated fields will be appended by default.
  FieldMaskUtil::FromString("payload.repeated_int32", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  ASSERT_EQ(2, nested_dst.payload().repeated_int32_size());
  EXPECT_EQ(5678, nested_dst.payload().repeated_int32(0));
  EXPECT_EQ(1234, nested_dst.payload().repeated_int32(1));
  // Change the behavior to replace repeated fields.
  options.set_replace_repeated_fields(true);
  FieldMaskUtil::FromString("payload.repeated_int32", &mask);
  FieldMaskUtil::MergeMessageTo(nested_src, mask, options, &nested_dst);
  ASSERT_EQ(1, nested_dst.payload().repeated_int32_size());
  EXPECT_EQ(1234, nested_dst.payload().repeated_int32(0));
}

TEST(FieldMaskUtilTest, TrimMessage) {
#define TEST_TRIM_ONE_PRIMITIVE_FIELD(field_name)    \
  {                                                  \
    TestAllTypes msg;                                \
    TestUtil::SetAllFields(&msg);                    \
    TestAllTypes tmp;                                \
    tmp.set_##field_name(msg.field_name());          \
    FieldMask mask;                                  \
    mask.add_paths(#field_name);                     \
    FieldMaskUtil::TrimMessage(mask, &msg);          \
    EXPECT_EQ(tmp.DebugString(), msg.DebugString()); \
  }
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_int32)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_int64)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_uint32)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_uint64)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_sint32)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_sint64)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_fixed32)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_fixed64)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_sfixed32)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_sfixed64)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_float)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_double)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_bool)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_string)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_bytes)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_nested_enum)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_foreign_enum)
  TEST_TRIM_ONE_PRIMITIVE_FIELD(optional_import_enum)
#undef TEST_TRIM_ONE_PRIMITIVE_FIELD

#define TEST_TRIM_ONE_FIELD(field_name)                  \
  {                                                      \
    TestAllTypes msg;                                    \
    TestUtil::SetAllFields(&msg);                        \
    TestAllTypes tmp;                                    \
    *tmp.mutable_##field_name() = msg.field_name();      \
    FieldMask mask;                                      \
    mask.add_paths(#field_name);                         \
    EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &msg)); \
    EXPECT_EQ(tmp.DebugString(), msg.DebugString());     \
  }
  TEST_TRIM_ONE_FIELD(optional_nested_message)
  TEST_TRIM_ONE_FIELD(optional_foreign_message)
  TEST_TRIM_ONE_FIELD(optional_import_message)

  TEST_TRIM_ONE_FIELD(repeated_int32)
  TEST_TRIM_ONE_FIELD(repeated_int64)
  TEST_TRIM_ONE_FIELD(repeated_uint32)
  TEST_TRIM_ONE_FIELD(repeated_uint64)
  TEST_TRIM_ONE_FIELD(repeated_sint32)
  TEST_TRIM_ONE_FIELD(repeated_sint64)
  TEST_TRIM_ONE_FIELD(repeated_fixed32)
  TEST_TRIM_ONE_FIELD(repeated_fixed64)
  TEST_TRIM_ONE_FIELD(repeated_sfixed32)
  TEST_TRIM_ONE_FIELD(repeated_sfixed64)
  TEST_TRIM_ONE_FIELD(repeated_float)
  TEST_TRIM_ONE_FIELD(repeated_double)
  TEST_TRIM_ONE_FIELD(repeated_bool)
  TEST_TRIM_ONE_FIELD(repeated_string)
  TEST_TRIM_ONE_FIELD(repeated_bytes)
  TEST_TRIM_ONE_FIELD(repeated_nested_message)
  TEST_TRIM_ONE_FIELD(repeated_foreign_message)
  TEST_TRIM_ONE_FIELD(repeated_import_message)
  TEST_TRIM_ONE_FIELD(repeated_nested_enum)
  TEST_TRIM_ONE_FIELD(repeated_foreign_enum)
  TEST_TRIM_ONE_FIELD(repeated_import_enum)
#undef TEST_TRIM_ONE_FIELD

  // Test trim nested fields.
  NestedTestAllTypes nested_msg;
  nested_msg.mutable_child()->mutable_payload()->set_optional_int32(1234);
  nested_msg.mutable_child()
      ->mutable_child()
      ->mutable_payload()
      ->set_optional_int32(5678);
  NestedTestAllTypes trimmed_msg(nested_msg);
  FieldMask mask;
  FieldMaskUtil::FromString("child.payload", &mask);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(1234, trimmed_msg.child().payload().optional_int32());
  EXPECT_EQ(0, trimmed_msg.child().child().payload().optional_int32());

  trimmed_msg = nested_msg;
  FieldMaskUtil::FromString("child.child.payload", &mask);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(0, trimmed_msg.child().payload().optional_int32());
  EXPECT_EQ(5678, trimmed_msg.child().child().payload().optional_int32());

  trimmed_msg = nested_msg;
  FieldMaskUtil::FromString("child", &mask);
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(1234, trimmed_msg.child().payload().optional_int32());
  EXPECT_EQ(5678, trimmed_msg.child().child().payload().optional_int32());

  trimmed_msg = nested_msg;
  FieldMaskUtil::FromString("child.child", &mask);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(0, trimmed_msg.child().payload().optional_int32());
  EXPECT_EQ(5678, trimmed_msg.child().child().payload().optional_int32());

  // Verify than an empty FieldMask trims nothing
  TestAllTypes all_types_msg;
  TestUtil::SetAllFields(&all_types_msg);
  TestAllTypes trimmed_all_types(all_types_msg);
  FieldMask empty_mask;
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(empty_mask, &trimmed_all_types));
  EXPECT_EQ(trimmed_all_types.DebugString(), all_types_msg.DebugString());

  // Test trim required fields with keep_required_fields is set true.
  FieldMaskUtil::TrimOptions options;
  TestRequired required_msg_1;
  required_msg_1.set_a(1234);
  required_msg_1.set_b(3456);
  required_msg_1.set_c(5678);
  TestRequired trimmed_required_msg_1(required_msg_1);
  FieldMaskUtil::FromString("dummy2", &mask);
  options.set_keep_required_fields(true);
  EXPECT_FALSE(
      FieldMaskUtil::TrimMessage(mask, &trimmed_required_msg_1, options));
  EXPECT_EQ(trimmed_required_msg_1.DebugString(), required_msg_1.DebugString());

  // Test trim required fields with keep_required_fields is set false.
  required_msg_1.clear_a();
  required_msg_1.clear_b();
  required_msg_1.clear_c();
  options.set_keep_required_fields(false);
  EXPECT_TRUE(
      FieldMaskUtil::TrimMessage(mask, &trimmed_required_msg_1, options));
  EXPECT_EQ(trimmed_required_msg_1.DebugString(), required_msg_1.DebugString());

  // Test trim required message with keep_required_fields is set true.
  TestRequiredMessage required_msg_2;
  required_msg_2.mutable_optional_message()->set_a(1234);
  required_msg_2.mutable_optional_message()->set_b(3456);
  required_msg_2.mutable_optional_message()->set_c(5678);
  required_msg_2.mutable_required_message()->set_a(1234);
  required_msg_2.mutable_required_message()->set_b(3456);
  required_msg_2.mutable_required_message()->set_c(5678);
  required_msg_2.mutable_required_message()->set_dummy2(7890);
  TestRequired* repeated_msg = required_msg_2.add_repeated_message();
  repeated_msg->set_a(1234);
  repeated_msg->set_b(3456);
  repeated_msg->set_c(5678);
  TestRequiredMessage trimmed_required_msg_2(required_msg_2);
  FieldMaskUtil::FromString("optional_message.dummy2", &mask);
  options.set_keep_required_fields(true);
  required_msg_2.clear_repeated_message();
  required_msg_2.mutable_required_message()->clear_dummy2();
  EXPECT_TRUE(
      FieldMaskUtil::TrimMessage(mask, &trimmed_required_msg_2, options));
  EXPECT_EQ(trimmed_required_msg_2.DebugString(), required_msg_2.DebugString());

  FieldMaskUtil::FromString("required_message", &mask);
  required_msg_2.mutable_required_message()->set_dummy2(7890);
  trimmed_required_msg_2.mutable_required_message()->set_dummy2(7890);
  required_msg_2.clear_optional_message();
  EXPECT_TRUE(
      FieldMaskUtil::TrimMessage(mask, &trimmed_required_msg_2, options));
  EXPECT_EQ(trimmed_required_msg_2.DebugString(), required_msg_2.DebugString());

  // Test trim required message with keep_required_fields is set false.
  FieldMaskUtil::FromString("required_message.dummy2", &mask);
  required_msg_2.mutable_required_message()->clear_a();
  required_msg_2.mutable_required_message()->clear_b();
  required_msg_2.mutable_required_message()->clear_c();
  options.set_keep_required_fields(false);
  EXPECT_TRUE(
      FieldMaskUtil::TrimMessage(mask, &trimmed_required_msg_2, options));
  EXPECT_EQ(trimmed_required_msg_2.DebugString(), required_msg_2.DebugString());

  // Verify that trimming an empty message has no effect. In particular, fields
  // mentioned in the field mask should not be created or changed.
  TestAllTypes empty_msg;
  FieldMaskUtil::FromString(
      "optional_int32,optional_bytes,optional_nested_message.bb", &mask);
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &empty_msg));
  EXPECT_FALSE(empty_msg.has_optional_int32());
  EXPECT_FALSE(empty_msg.has_optional_bytes());
  EXPECT_FALSE(empty_msg.has_optional_nested_message());

  // Verify trimming of oneof fields. This should work as expected even if
  // multiple elements of the same oneof are included in the FieldMask.
  TestAllTypes oneof_msg;
  oneof_msg.set_oneof_uint32(11);
  FieldMaskUtil::FromString("oneof_uint32,oneof_nested_message.bb", &mask);
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &oneof_msg));
  EXPECT_EQ(11, oneof_msg.oneof_uint32());
}

TEST(FieldMaskUtilTest, TrimMessageRepeatedField) {
  FieldMask f1_mask;
  FieldMaskUtil::FromString("repeated_nested_message.f1", &f1_mask);
  TestTrimMessageRepeatedField msg = ParseTextOrDie(R"pb(
    repeated_nested_message { f1: 1234 }
    repeated_nested_message { f1: 5678 f2: 9012 }
    repeated_nested_message { f2: 9012 }
  )pb");
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
  EXPECT_THAT(msg, EqualsProto(R"pb(
                repeated_nested_message { f1: 1234 }
                repeated_nested_message { f1: 5678 }
                repeated_nested_message {}
              )pb"));
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
}

TEST(FieldMaskUtilTest, TrimMessageRepeatedFieldLastFieldUnchanged) {
  FieldMask f1_mask;
  FieldMaskUtil::FromString("repeated_nested_message.f1", &f1_mask);
  // The last field will not be modified but TrimMessage should still return
  // true because the message was modified.
  TestTrimMessageRepeatedField msg = ParseTextOrDie(R"pb(
    repeated_nested_message { f1: 5678 f2: 9012 }
    repeated_nested_message { f1: 1234 }
  )pb");
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
  EXPECT_THAT(msg, EqualsProto(R"pb(
                repeated_nested_message { f1: 5678 }
                repeated_nested_message { f1: 1234 }
              )pb"));
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
}

TEST(FieldMaskUtilTest, LastFieldUnchangedStillReturnsTrue) {
  FieldMask f1_mask;
  FieldMaskUtil::FromString("nested_message.f1,nested_message2.f1", &f1_mask);
  // The first nested message is modified, but the second is not. The function
  // should return true and not get over written because nested_message2 is not
  // modified.
  TestTrimMessageRepeatedField msg = ParseTextOrDie(R"pb(
    nested_message { f2: 1234 }
    nested_message2 { f1: 5678 }
  )pb");
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
  EXPECT_THAT(msg, EqualsProto(R"pb(
                nested_message {}
                nested_message2 { f1: 5678 }
              )pb"));
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(f1_mask, &msg));
}

TEST(FieldMaskUtilTest, TrimMessageReturnValue) {
  FieldMask mask;
  TestAllTypes trimmed_msg;
  TestAllTypes default_msg;

  // Field mask on optional field.
  FieldMaskUtil::FromString("optional_int32", &mask);

  // Verify that if a message is updated by FieldMaskUtil::TrimMessage(), the
  // function returns true.
  // Test on primary field.
  trimmed_msg.set_optional_string("abc");
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.DebugString(), default_msg.DebugString());
  trimmed_msg.Clear();

  // Test on repeated primary field.
  trimmed_msg.add_repeated_string("abc");
  trimmed_msg.add_repeated_string("def");
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.DebugString(), default_msg.DebugString());
  trimmed_msg.Clear();

  // Test on nested message.
  trimmed_msg.mutable_optional_nested_message()->set_bb(123);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.DebugString(), default_msg.DebugString());
  trimmed_msg.Clear();

  // Test on repeated nested message.
  trimmed_msg.add_repeated_nested_message()->set_bb(123);
  trimmed_msg.add_repeated_nested_message()->set_bb(456);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.DebugString(), default_msg.DebugString());
  trimmed_msg.Clear();

  // Test on oneof field.
  trimmed_msg.set_oneof_uint32(123);
  EXPECT_TRUE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.DebugString(), default_msg.DebugString());
  trimmed_msg.Clear();

  // If there is no field set other then those allowlisted,
  // FieldMaskUtil::TrimMessage() should return false.
  trimmed_msg.set_optional_int32(123);
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.optional_int32(), 123);
  trimmed_msg.Clear();

  // Field mask on repeated field.
  FieldMaskUtil::FromString("repeated_string", &mask);
  trimmed_msg.add_repeated_string("abc");
  trimmed_msg.add_repeated_string("def");
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.repeated_string(0), "abc");
  EXPECT_EQ(trimmed_msg.repeated_string(1), "def");
  trimmed_msg.Clear();

  // Field mask on nested message.
  FieldMaskUtil::FromString("optional_nested_message.bb", &mask);
  trimmed_msg.mutable_optional_nested_message()->set_bb(123);
  EXPECT_FALSE(FieldMaskUtil::TrimMessage(mask, &trimmed_msg));
  EXPECT_EQ(trimmed_msg.optional_nested_message().bb(), 123);
  trimmed_msg.Clear();

  // TODO: field mask on repeated nested message is not yet
  // supported.
}

TEST(FieldMaskUtilTest, TestEmptyFieldMaskString) {
  FieldMask mask;
  // An empty FieldMask string should be a zero-paths FieldMask.
  FieldMaskUtil::FromString("", &mask);
  EXPECT_TRUE(mask.paths().empty());
}

TEST(FieldMaskUtilTest, TestCanonicalizeFieldMaskWithEmptyPath) {
  // A manually constructed FieldMask may contain paths which are empty. Such
  // a path doesn't make any sense and is malformed, but canonicalizing such
  // a mask should result in a zero-paths FieldMask.
  FieldMask mask;
  mask.add_paths("");
  mask.add_paths("");
  mask.add_paths("");

  FieldMask canonical;
  FieldMaskUtil::ToCanonicalForm(mask, &canonical);
  EXPECT_TRUE(canonical.paths().empty());
}

TEST(FieldMaskUtilTest, TestCanonicalizeFieldMaskWithEmptyAndNonEmptyPaths) {
  // A manually constructed FieldMask may contain paths which are empty. Such
  // a path doesn't make any sense and is malformed, but canonicalizing such
  // a mask remove those empty paths.
  FieldMask mask;
  mask.add_paths("");
  mask.add_paths("a.b");

  FieldMask canonical;
  FieldMaskUtil::ToCanonicalForm(mask, &canonical);
  EXPECT_EQ(canonical.paths().size(), 1);
  EXPECT_EQ(canonical.paths(0), "a.b");

  FieldMask other;
  other.add_paths("");
  other.add_paths("a");
  FieldMask intersected;
  FieldMaskUtil::Intersect(mask, other, &intersected);
  EXPECT_EQ(intersected.paths().size(), 1);
  EXPECT_EQ(intersected.paths(0), "a.b");
}



TEST(FieldMaskUtilTest, MergeMessageMaterializeEvenIfUnsetOnSource) {
  FieldMask mask;
  FieldMaskUtil::FromString("payload.optional_int32", &mask);

  // Default behavior (materialize_even_if_unset_on_source == true) creates an
  // empty parent submessage even when unset in both source and destination.
  {
    NestedTestAllTypes src, dst;
    FieldMaskUtil::MergeOptions options;
    EXPECT_TRUE(options.materialize_even_if_unset_on_source());
    FieldMaskUtil::MergeMessageTo(src, mask, options, &dst);
    EXPECT_TRUE(dst.has_payload());
    EXPECT_FALSE(dst.payload().has_optional_int32());
  }

  FieldMaskUtil::MergeOptions skip_unset_options;
  skip_unset_options.set_materialize_even_if_unset_on_source(false);

  // Unset parent in both source and destination is not materialized.
  for (bool replace_message_fields : {false, true}) {
    NestedTestAllTypes src, dst;
    FieldMaskUtil::MergeOptions options = skip_unset_options;
    options.set_replace_message_fields(replace_message_fields);
    FieldMaskUtil::MergeMessageTo(src, mask, options, &dst);
    EXPECT_FALSE(dst.has_payload());
  }

  // Present in source only (even when empty) still creates the parent.
  {
    NestedTestAllTypes src, dst;
    src.mutable_payload();
    FieldMaskUtil::MergeMessageTo(src, mask, skip_unset_options, &dst);
    EXPECT_TRUE(dst.has_payload());
    EXPECT_FALSE(dst.payload().has_optional_int32());
  }

  // Set outer parent still skips unset intermediate submessages.
  {
    NestedTestAllTypes src, dst;
    dst.mutable_child();
    FieldMask nested_mask;
    FieldMaskUtil::FromString("child.payload.optional_int32", &nested_mask);
    FieldMaskUtil::MergeMessageTo(src, nested_mask, skip_unset_options, &dst);
    EXPECT_TRUE(dst.has_child());
    EXPECT_FALSE(dst.child().has_payload());
  }

  // Present in destination only still clears the masked leaf while preserving
  // unmasked siblings.
  {
    NestedTestAllTypes src, dst;
    dst.mutable_payload()->set_optional_int32(1234);
    dst.mutable_payload()->set_optional_int64(5678);
    FieldMaskUtil::MergeMessageTo(src, mask, skip_unset_options, &dst);
    EXPECT_TRUE(dst.has_payload());
    EXPECT_FALSE(dst.payload().has_optional_int32());
    EXPECT_EQ(dst.payload().optional_int64(), 5678);
  }

  // Unset oneof submessage path does not clobber another active oneof branch.
  {
    TestAllTypes src, dst;
    dst.set_oneof_uint32(11);
    FieldMask oneof_mask;
    FieldMaskUtil::FromString("oneof_nested_message.bb", &oneof_mask);
    FieldMaskUtil::MergeMessageTo(src, oneof_mask, skip_unset_options, &dst);
    EXPECT_TRUE(dst.has_oneof_uint32());
    EXPECT_EQ(dst.oneof_uint32(), 11);
    EXPECT_FALSE(dst.has_oneof_nested_message());
  }

  // Deep dotted path on empty messages does not recurse or allocate parents.
  {
    constexpr int kDepth = 100000;
    std::string deep_path = "child";
    for (int i = 1; i < kDepth; ++i) {
      deep_path += ".child";
    }
    deep_path += ".payload.optional_int32";
    FieldMask deep_mask;
    FieldMaskUtil::FromString(deep_path, &deep_mask);
    NestedTestAllTypes src, dst;
    FieldMaskUtil::MergeMessageTo(src, deep_mask, skip_unset_options, &dst);
    EXPECT_FALSE(dst.has_child());
  }
}

}  // namespace
}  // namespace util
}  // namespace protobuf
}  // namespace google
