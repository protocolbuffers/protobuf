// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#include "google/protobuf/reflection_ops.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/status/statusor.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_join.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/generated_message_util.h"
#include "google/protobuf/map_unittest.pb.h"
#include "google/protobuf/port.h"
#include "google/protobuf/test_util.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/unittest_import.pb.h"


namespace google {
namespace protobuf {
namespace internal {
namespace {

using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::EndsWith;
using ::testing::Ge;
using ::testing::Lt;
using ::testing::StartsWith;

TEST(ReflectionOpsTest, SanityCheck) {
  unittest::TestAllTypes message;

  TestUtil::SetAllFields(&message);
  TestUtil::ExpectAllFieldsSet(message);
}

TEST(ReflectionOpsTest, Copy) {
  unittest::TestAllTypes message, message2;

  TestUtil::SetAllFields(&message);

  ReflectionOps::Copy(message, &message2);

  TestUtil::ExpectAllFieldsSet(message2);

  // Copying from self should be a no-op.
  ReflectionOps::Copy(message2, &message2);
  TestUtil::ExpectAllFieldsSet(message2);
}

TEST(ReflectionOpsTest, CopyExtensions) {
  unittest::TestAllExtensions message, message2;

  TestUtil::SetAllExtensions(&message);

  ReflectionOps::Copy(message, &message2);

  TestUtil::ExpectAllExtensionsSet(message2);
}

TEST(ReflectionOpsTest, CopyOneof) {
  unittest::TestOneof2 message, message2;
  TestUtil::SetOneof1(&message);
  ReflectionOps::Copy(message, &message2);
  TestUtil::ExpectOneofSet1(message2);

  TestUtil::SetOneof2(&message);
  TestUtil::ExpectOneofSet2(message);
  ReflectionOps::Copy(message, &message2);
  TestUtil::ExpectOneofSet2(message2);
}

TEST(ReflectionOpsTest, Merge) {
  // Note:  Copy is implemented in terms of Merge() so technically the Copy
  //   test already tested most of this.

  unittest::TestAllTypes message, message2;

  TestUtil::SetAllFields(&message);

  // This field will test merging into an empty spot.
  message2.set_optional_int32(message.optional_int32());
  message.clear_optional_int32();

  // This tests overwriting.
  message2.set_optional_string(message.optional_string());
  message.set_optional_string("something else");

  // This tests concatenating.
  message2.add_repeated_int32(message.repeated_int32(1));
  int32_t i = message.repeated_int32(0);
  message.clear_repeated_int32();
  message.add_repeated_int32(i);

  ReflectionOps::Merge(message2, &message);

  TestUtil::ExpectAllFieldsSet(message);
}

TEST(ReflectionOpsTest, MergeExtensions) {
  // Note:  Copy is implemented in terms of Merge() so technically the Copy
  //   test already tested most of this.

  unittest::TestAllExtensions message, message2;

  TestUtil::SetAllExtensions(&message);

  // This field will test merging into an empty spot.
  message2.SetExtension(
      unittest::optional_int32_extension,
      message.GetExtension(unittest::optional_int32_extension));
  message.ClearExtension(unittest::optional_int32_extension);

  // This tests overwriting.
  message2.SetExtension(
      unittest::optional_string_extension,
      message.GetExtension(unittest::optional_string_extension));
  message.SetExtension(unittest::optional_string_extension, "something else");

  // This tests concatenating.
  message2.AddExtension(
      unittest::repeated_int32_extension,
      message.GetExtension(unittest::repeated_int32_extension, 1));
  int32_t i = message.GetExtension(unittest::repeated_int32_extension, 0);
  message.ClearExtension(unittest::repeated_int32_extension);
  message.AddExtension(unittest::repeated_int32_extension, i);

  ReflectionOps::Merge(message2, &message);

  TestUtil::ExpectAllExtensionsSet(message);
}

TEST(ReflectionOpsTest, MergeUnknown) {
  // Test that the messages' UnknownFieldSets are correctly merged.
  unittest::TestEmptyMessage message1, message2;
  message1.mutable_unknown_fields()->AddVarint(1234, 1);
  message2.mutable_unknown_fields()->AddVarint(1234, 2);

  ReflectionOps::Merge(message2, &message1);

  ASSERT_EQ(2, message1.unknown_fields().field_count());
  ASSERT_EQ(UnknownField::TYPE_VARINT,
            message1.unknown_fields().field(0).type());
  EXPECT_EQ(1, message1.unknown_fields().field(0).varint());
  ASSERT_EQ(UnknownField::TYPE_VARINT,
            message1.unknown_fields().field(1).type());
  EXPECT_EQ(2, message1.unknown_fields().field(1).varint());
}

TEST(ReflectionOpsTest, MergeOneof) {
  unittest::TestOneof2 message1, message2;
  TestUtil::SetOneof1(&message1);

  // Merge to empty message
  ReflectionOps::Merge(message1, &message2);
  TestUtil::ExpectOneofSet1(message2);

  // Merge with the same oneof fields
  ReflectionOps::Merge(message1, &message2);
  TestUtil::ExpectOneofSet1(message2);

  // Merge with different oneof fields
  TestUtil::SetOneof2(&message1);
  ReflectionOps::Merge(message1, &message2);
  TestUtil::ExpectOneofSet2(message2);
}

#if GTEST_HAS_DEATH_TEST

TEST(ReflectionOpsTest, MergeFromSelf) {
  // Note:  Copy is implemented in terms of Merge() so technically the Copy
  //   test already tested most of this.

  unittest::TestAllTypes message;

  EXPECT_DEATH(ReflectionOps::Merge(message, &message), "&from");
}

#endif  // GTEST_HAS_DEATH_TEST


TEST(ReflectionOpsTest, Clear) {
  unittest::TestAllTypes message;

  TestUtil::SetAllFields(&message);

  ReflectionOps::Clear(&message);

  TestUtil::ExpectClear(message);

  // NOTE: This is testing behavior, but no a real contract guarantee!
  //
  // Check that getting embedded messages returns the objects created during
  // SetAllFields() rather than default instances.
  // However, do not test this with split fields because they might still return
  // the default instance.
  if constexpr (!internal::ForceSplitFieldsInProtoc()) {
    EXPECT_NE(&unittest::TestAllTypes::OptionalGroup::default_instance(),
              &message.optionalgroup());
    EXPECT_NE(&unittest::TestAllTypes::NestedMessage::default_instance(),
              &message.optional_nested_message());
    EXPECT_NE(&unittest::ForeignMessage::default_instance(),
              &message.optional_foreign_message());
    EXPECT_NE(&unittest_import::ImportMessage::default_instance(),
              &message.optional_import_message());
  }
}

TEST(ReflectionOpsTest, ClearExtensions) {
  unittest::TestAllExtensions message;

  TestUtil::SetAllExtensions(&message);

  ReflectionOps::Clear(&message);

  TestUtil::ExpectExtensionsClear(message);

  // Check that getting embedded messages returns the objects created during
  // SetAllExtensions() rather than default instances.
  EXPECT_NE(&unittest::OptionalGroup_extension::default_instance(),
            &message.GetExtension(unittest::optionalgroup_extension));
  EXPECT_NE(&unittest::TestAllTypes::NestedMessage::default_instance(),
            &message.GetExtension(unittest::optional_nested_message_extension));
  EXPECT_NE(
      &unittest::ForeignMessage::default_instance(),
      &message.GetExtension(unittest::optional_foreign_message_extension));
  EXPECT_NE(&unittest_import::ImportMessage::default_instance(),
            &message.GetExtension(unittest::optional_import_message_extension));
}

TEST(ReflectionOpsTest, ClearUnknown) {
  // Test that the message's UnknownFieldSet is correctly cleared.
  unittest::TestEmptyMessage message;
  message.mutable_unknown_fields()->AddVarint(1234, 1);

  ReflectionOps::Clear(&message);

  EXPECT_EQ(0, message.unknown_fields().field_count());
}

TEST(ReflectionOpsTest, ClearOneof) {
  unittest::TestOneof2 message;

  TestUtil::ExpectOneofClear(message);
  TestUtil::SetOneof1(&message);
  TestUtil::ExpectOneofSet1(message);
  ReflectionOps::Clear(&message);
  TestUtil::ExpectOneofClear(message);

  TestUtil::SetOneof1(&message);
  TestUtil::ExpectOneofSet1(message);
  TestUtil::SetOneof2(&message);
  TestUtil::ExpectOneofSet2(message);
  ReflectionOps::Clear(&message);
  TestUtil::ExpectOneofClear(message);
}

TEST(ReflectionOpsTest, DiscardUnknownFields) {
  unittest::TestAllTypes message;
  TestUtil::SetAllFields(&message);

  // Set some unknown fields in message.
  message.mutable_unknown_fields()->AddVarint(123456, 654321);
  message.mutable_optional_nested_message()
      ->mutable_unknown_fields()
      ->AddVarint(123456, 654321);
  message.mutable_repeated_nested_message(0)
      ->mutable_unknown_fields()
      ->AddVarint(123456, 654321);

  EXPECT_EQ(1, message.unknown_fields().field_count());
  EXPECT_EQ(1,
            message.optional_nested_message().unknown_fields().field_count());
  EXPECT_EQ(1,
            message.repeated_nested_message(0).unknown_fields().field_count());

  // Discard them.
  ReflectionOps::DiscardUnknownFields(&message);
  TestUtil::ExpectAllFieldsSet(message);

  EXPECT_EQ(0, message.unknown_fields().field_count());
  EXPECT_EQ(0,
            message.optional_nested_message().unknown_fields().field_count());
  EXPECT_EQ(0,
            message.repeated_nested_message(0).unknown_fields().field_count());
}

TEST(ReflectionOpsTest, DiscardUnknownFieldsIsANoopIfNotPresent) {
  unittest::TestAllTypes message;
  EXPECT_EQ(&message.unknown_fields(),
            &google::protobuf::UnknownFieldSet::default_instance());
  ReflectionOps::DiscardUnknownFields(&message);
  EXPECT_EQ(&message.unknown_fields(),
            &google::protobuf::UnknownFieldSet::default_instance());
}

TEST(ReflectionOpsTest, DiscardUnknownExtensions) {
  unittest::TestAllExtensions message;
  TestUtil::SetAllExtensions(&message);

  // Set some unknown fields.
  message.mutable_unknown_fields()->AddVarint(123456, 654321);
  message.MutableExtension(unittest::optional_nested_message_extension)
      ->mutable_unknown_fields()
      ->AddVarint(123456, 654321);
  message.MutableExtension(unittest::repeated_nested_message_extension, 0)
      ->mutable_unknown_fields()
      ->AddVarint(123456, 654321);

  EXPECT_EQ(1, message.unknown_fields().field_count());
  EXPECT_EQ(1, message.GetExtension(unittest::optional_nested_message_extension)
                   .unknown_fields()
                   .field_count());
  EXPECT_EQ(1,
            message.GetExtension(unittest::repeated_nested_message_extension, 0)
                .unknown_fields()
                .field_count());

  // Discard them.
  ReflectionOps::DiscardUnknownFields(&message);
  TestUtil::ExpectAllExtensionsSet(message);

  EXPECT_EQ(0, message.unknown_fields().field_count());
  EXPECT_EQ(0, message.GetExtension(unittest::optional_nested_message_extension)
                   .unknown_fields()
                   .field_count());
  EXPECT_EQ(0,
            message.GetExtension(unittest::repeated_nested_message_extension, 0)
                .unknown_fields()
                .field_count());
}

TEST(ReflectionOpsTest, IsInitialized) {
  unittest::TestRequired message;

  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                            /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
  message.set_a(1);
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                            /*check_descendants=*/true));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
  message.set_b(2);
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                            /*check_descendants=*/true));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
  message.set_c(3);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, ForeignIsInitialized) {
  unittest::TestRequiredForeign message;

  // Starts out initialized because the foreign message is itself an optional
  // field.
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  // Once we create that field, the message is no longer initialized.
  message.mutable_optional_message();
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));

  // Initialize it.  Now we're initialized.
  message.mutable_optional_message()->set_a(1);
  message.mutable_optional_message()->set_b(2);
  message.mutable_optional_message()->set_c(3);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  // Add a repeated version of the message.  No longer initialized.
  unittest::TestRequired* sub_message = message.add_repeated_message();
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));

  // Initialize that repeated version.
  sub_message->set_a(1);
  sub_message->set_b(2);
  sub_message->set_c(3);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, ExtensionIsInitialized) {
  unittest::TestAllExtensions message;

  // Starts out initialized because the foreign message is itself an optional
  // field.
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  // Once we create that field, the message is no longer initialized.
  message.MutableExtension(unittest::TestRequired::single);
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));

  // Initialize it.  Now we're initialized.
  message.MutableExtension(unittest::TestRequired::single)->set_a(1);
  message.MutableExtension(unittest::TestRequired::single)->set_b(2);
  message.MutableExtension(unittest::TestRequired::single)->set_c(3);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  // Add a repeated version of the message.  No longer initialized.
  message.AddExtension(unittest::TestRequired::multi);
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));

  // Initialize that repeated version.
  message.MutableExtension(unittest::TestRequired::multi, 0)->set_a(1);
  message.MutableExtension(unittest::TestRequired::multi, 0)->set_b(2);
  message.MutableExtension(unittest::TestRequired::multi, 0)->set_c(3);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, OneofIsInitialized) {
  unittest::TestRequiredOneof message;
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  message.mutable_foo_message();
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));

  message.set_foo_int(1);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));

  message.mutable_foo_message();
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));
  message.mutable_foo_message()->set_required_double(0.1);
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, EmptyMapIsInitialized) {
  unittest::TestRequired message;
  message.set_a(1);
  message.set_b(2);
  message.set_c(3);
  (void)message.mutable_map_field();
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, MapIsNotInitializedIfValuesAreNotInitialized) {
  unittest::TestRequired message;
  message.set_a(1);
  message.set_b(2);
  message.set_c(3);

  unittest::TestRequired sub_message;
  message.mutable_map_field()->insert({"key", std::move(sub_message)});
  EXPECT_FALSE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_FALSE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                            /*check_descendants=*/true));
}

TEST(ReflectionOpsTest, MapIsInitializedIfValuesAreInitialized) {
  unittest::TestRequired message;
  message.set_a(1);
  message.set_b(2);
  message.set_c(3);

  unittest::TestRequired sub_message;
  sub_message.set_a(1);
  sub_message.set_b(2);
  sub_message.set_c(3);
  message.mutable_map_field()->insert({"key", std::move(sub_message)});
  EXPECT_TRUE(ReflectionOps::IsInitialized(message));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/true,
                                           /*check_descendants=*/false));
  EXPECT_TRUE(ReflectionOps::IsInitialized(message, /*check_fields=*/false,
                                           /*check_descendants=*/true));
}

static std::string FindInitializationErrors(const Message& message) {
  std::vector<std::string> errors;
  ReflectionOps::FindInitializationErrors(message, "", &errors);
  return absl::StrJoin(errors, ",");
}

TEST(ReflectionOpsTest, FindInitializationErrors) {
  unittest::TestRequired message;
  EXPECT_EQ("a,b,c", FindInitializationErrors(message));
}

TEST(ReflectionOpsTest, FindForeignInitializationErrors) {
  unittest::TestRequiredForeign message;
  message.mutable_optional_message();
  message.add_repeated_message();
  message.add_repeated_message();
  EXPECT_EQ(
      "optional_message.a,"
      "optional_message.b,"
      "optional_message.c,"
      "repeated_message[0].a,"
      "repeated_message[0].b,"
      "repeated_message[0].c,"
      "repeated_message[1].a,"
      "repeated_message[1].b,"
      "repeated_message[1].c",
      FindInitializationErrors(message));
}

TEST(ReflectionOpsTest, FindExtensionInitializationErrors) {
  unittest::TestAllExtensions message;
  message.MutableExtension(unittest::TestRequired::single);
  message.AddExtension(unittest::TestRequired::multi);
  message.AddExtension(unittest::TestRequired::multi);
  EXPECT_EQ(
      "(proto2_unittest.TestRequired.single).a,"
      "(proto2_unittest.TestRequired.single).b,"
      "(proto2_unittest.TestRequired.single).c,"
      "(proto2_unittest.TestRequired.multi)[0].a,"
      "(proto2_unittest.TestRequired.multi)[0].b,"
      "(proto2_unittest.TestRequired.multi)[0].c,"
      "(proto2_unittest.TestRequired.multi)[1].a,"
      "(proto2_unittest.TestRequired.multi)[1].b,"
      "(proto2_unittest.TestRequired.multi)[1].c",
      FindInitializationErrors(message));
}

TEST(ReflectionOpsTest, FindOneofInitializationErrors) {
  unittest::TestRequiredOneof message;
  message.mutable_foo_message();
  EXPECT_EQ("foo_message.required_double", FindInitializationErrors(message));
}

TEST(ReflectionOpsTest, FindNestedInitializationErrors) {
  unittest::TestNestedRequiredForeign message;
  message.mutable_child()->mutable_payload()->mutable_optional_message();
  message.mutable_child()->mutable_payload()->add_repeated_message();
  message.mutable_child()->mutable_payload()->add_repeated_message();
  message.mutable_payload()->mutable_optional_message();
  EXPECT_EQ(
      "child.payload.optional_message.a,"
      "child.payload.optional_message.b,"
      "child.payload.optional_message.c,"
      "child.payload.repeated_message[0].a,"
      "child.payload.repeated_message[0].b,"
      "child.payload.repeated_message[0].c,"
      "child.payload.repeated_message[1].a,"
      "child.payload.repeated_message[1].b,"
      "child.payload.repeated_message[1].c,"
      "payload.optional_message.a,"
      "payload.optional_message.b,"
      "payload.optional_message.c",
      FindInitializationErrors(message));
}

TEST(ReflectionOpsTest, FindInitializationErrorsTruncatesManyErrors) {
  unittest::TestRequiredForeign message;
  for (int i = 0; i < 10000; ++i) {
    message.add_repeated_message();
  }

  std::string wire;
  ASSERT_TRUE(message.SerializePartialToString(&wire));

  unittest::TestRequiredForeign parsed;
  EXPECT_FALSE(parsed.ParseFromString(wire));

  std::vector<std::string> errors;
  parsed.FindInitializationErrors(&errors);
  ASSERT_FALSE(errors.empty());
  EXPECT_EQ(errors.front(), "repeated_message[0].a");
  EXPECT_EQ(errors.back(), "...");
  EXPECT_LT(errors.size(), 200);

  std::string error_string = parsed.InitializationErrorString();
  EXPECT_THAT(error_string, StartsWith("repeated_message[0].a, "));
  EXPECT_THAT(error_string, EndsWith(", ..."));
  EXPECT_THAT(error_string.size(), AllOf(Ge(1024), Lt(2 * 1024)));
}

TEST(ReflectionOpsTest, FindInitializationErrorsLongSingleError) {
  const std::string prefix = absl::StrCat(std::string(64 * 1024, 'x'), ".");
  unittest::TestRequired message;
  message.set_b(1);
  message.set_c(2);

  // Even when a single error exceeds the byte limit, it is still reported and
  // not marked truncated if no additional errors exist.
  std::vector<std::string> errors;
  ReflectionOps::FindInitializationErrors(message, prefix, &errors);
  EXPECT_THAT(errors, ElementsAre(absl::StrCat(prefix, "a")));

  // Additional errors after exceeding the limit trigger truncation.
  message.Clear();
  errors.clear();
  ReflectionOps::FindInitializationErrors(message, prefix, &errors);
  EXPECT_THAT(errors, ElementsAre(absl::StrCat(prefix, "a"), "..."));

  // Truncation inside a singular submessage stops traversal before siblings.
  unittest::TestNestedRequiredForeign nested;
  nested.mutable_child()->mutable_payload()->mutable_optional_message();
  nested.mutable_payload()->mutable_optional_message();
  errors.clear();
  ReflectionOps::FindInitializationErrors(nested, prefix, &errors);
  EXPECT_THAT(
      errors,
      ElementsAre(absl::StrCat(prefix, "child.payload.optional_message.a"),
                  "..."));
}

TEST(ReflectionOpsTest, GenericSwap) {
  Arena arena;
  {
    unittest::TestAllTypes message;
    auto* arena_message = Arena::Create<unittest::TestAllTypes>(&arena);
    TestUtil::SetAllFields(arena_message);
    const uint64_t initial_arena_size = arena.SpaceUsed();

    GenericSwap(&message, arena_message);

    TestUtil::ExpectAllFieldsSet(message);
    TestUtil::ExpectClear(*arena_message);
    // The temp should be allocated on the arena in this case.
    EXPECT_GT(arena.SpaceUsed(), initial_arena_size);
  }
  {
    unittest::TestAllTypes message;
    auto* arena_message = Arena::Create<unittest::TestAllTypes>(&arena);
    TestUtil::SetAllFields(arena_message);
    const uint64_t initial_arena_size = arena.SpaceUsed();

    GenericSwap(arena_message, &message);

    TestUtil::ExpectAllFieldsSet(message);
    TestUtil::ExpectClear(*arena_message);
    // The temp should be allocated on the arena in this case.
    EXPECT_GT(arena.SpaceUsed(), initial_arena_size);
  }
}

}  // namespace
}  // namespace internal
}  // namespace protobuf
}  // namespace google
