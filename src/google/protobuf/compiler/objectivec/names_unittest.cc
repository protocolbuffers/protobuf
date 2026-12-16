// Protocol Buffers - Google's data interchange format
// Copyright 2014 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/objectivec/names.h"

#include <gtest/gtest.h>
#include "google/protobuf/descriptor.h"
#include "google/protobuf/descriptor.pb.h"
#include "google/protobuf/text_format.h"

namespace google {
namespace protobuf {
namespace compiler {
namespace objectivec {

namespace {

TEST(ObjCHelper, IsRetainedName) {
  EXPECT_TRUE(IsRetainedName("new"));
  EXPECT_TRUE(IsRetainedName("alloc"));
  EXPECT_TRUE(IsRetainedName("copy"));
  EXPECT_TRUE(IsRetainedName("mutableCopy"));
  EXPECT_TRUE(IsRetainedName("newFoo"));
  EXPECT_TRUE(IsRetainedName("allocFoo"));
  EXPECT_TRUE(IsRetainedName("copyFoo"));
  EXPECT_TRUE(IsRetainedName("mutableCopyFoo"));
  EXPECT_TRUE(IsRetainedName("new_foo"));
  EXPECT_TRUE(IsRetainedName("alloc_foo"));
  EXPECT_TRUE(IsRetainedName("copy_foo"));
  EXPECT_TRUE(IsRetainedName("mutableCopy_foo"));

  EXPECT_FALSE(IsRetainedName(""));
  EXPECT_FALSE(IsRetainedName("ne"));
  EXPECT_FALSE(IsRetainedName("all"));
  EXPECT_FALSE(IsRetainedName("co"));
  EXPECT_FALSE(IsRetainedName("mutable"));
  EXPECT_FALSE(IsRetainedName("New"));
  EXPECT_FALSE(IsRetainedName("Alloc"));
  EXPECT_FALSE(IsRetainedName("Copy"));
  EXPECT_FALSE(IsRetainedName("MutableCopy"));
  EXPECT_FALSE(IsRetainedName("newer"));
  EXPECT_FALSE(IsRetainedName("alloced"));
  EXPECT_FALSE(IsRetainedName("copying"));
  EXPECT_FALSE(IsRetainedName("mutableCopying"));

  EXPECT_FALSE(IsRetainedName("init"));
  EXPECT_FALSE(IsRetainedName("Create"));
  EXPECT_FALSE(IsRetainedName("Copy"));
}

TEST(ObjCHelper, IsInitName) {
  EXPECT_TRUE(IsInitName("init"));
  EXPECT_TRUE(IsInitName("initFoo"));
  EXPECT_TRUE(IsInitName("init_foo"));

  EXPECT_FALSE(IsInitName(""));
  EXPECT_FALSE(IsInitName("in"));
  EXPECT_FALSE(IsInitName("Init"));
  EXPECT_FALSE(IsInitName("inIt"));
  EXPECT_FALSE(IsInitName("initial"));
  EXPECT_FALSE(IsInitName("initiAl"));
  EXPECT_FALSE(IsInitName("fooInit"));
  EXPECT_FALSE(IsInitName("foo_init"));

  EXPECT_FALSE(IsInitName("new"));
  EXPECT_FALSE(IsInitName("alloc"));
  EXPECT_FALSE(IsInitName("copy"));
  EXPECT_FALSE(IsInitName("mutableCopy"));
  EXPECT_FALSE(IsInitName("Create"));
  EXPECT_FALSE(IsInitName("Copy"));
}

TEST(ObjCHelper, IsCreateName) {
  EXPECT_TRUE(IsCreateName("Create"));
  EXPECT_TRUE(IsCreateName("Copy"));
  EXPECT_TRUE(IsCreateName("CreateFoo"));
  EXPECT_TRUE(IsCreateName("CopyFoo"));
  EXPECT_TRUE(IsCreateName("Create_foo"));
  EXPECT_TRUE(IsCreateName("Copy_foo"));
  EXPECT_TRUE(IsCreateName("ReCreate"));
  EXPECT_TRUE(IsCreateName("ReCopy"));
  EXPECT_TRUE(IsCreateName("FOOCreate"));
  EXPECT_TRUE(IsCreateName("FOOCopy"));
  EXPECT_TRUE(IsCreateName("CreateWithCopy"));

  EXPECT_FALSE(IsCreateName(""));
  EXPECT_FALSE(IsCreateName("Crea"));
  EXPECT_FALSE(IsCreateName("Co"));
  EXPECT_FALSE(IsCreateName("create"));
  EXPECT_FALSE(IsCreateName("recreate"));
  EXPECT_FALSE(IsCreateName("recopy"));
  EXPECT_FALSE(IsCreateName("ReCreated"));
  EXPECT_FALSE(IsCreateName("ReCopying"));

  EXPECT_FALSE(IsCreateName("init"));
  EXPECT_FALSE(IsCreateName("new"));
  EXPECT_FALSE(IsCreateName("alloc"));
  EXPECT_FALSE(IsCreateName("copy"));
  EXPECT_TRUE(IsCreateName("mutableCopy"));
}

TEST(ObjCHelper, UnCamelCaseFieldName_GroupsAndEditionsDelimited) {
  DescriptorPool pool;

  FileDescriptorProto proto2_file_proto;
  ASSERT_TRUE(TextFormat::ParseFromString(
      R"pb(
        name: "test_proto2.proto"
        syntax: "proto2"
        message_type {
          name: "Proto2Msg"
          nested_type {
            name: "MyGroup"
            field { name: "a" number: 1 label: LABEL_OPTIONAL type: TYPE_INT32 }
          }
          field {
            name: "mygroup"
            number: 1
            label: LABEL_OPTIONAL
            type: TYPE_GROUP
            type_name: ".Proto2Msg.MyGroup"
          }
        }
      )pb",
      &proto2_file_proto));
  const FileDescriptor* proto2_file = pool.BuildFile(proto2_file_proto);
  ASSERT_NE(proto2_file, nullptr);
  const Descriptor* proto2_msg =
      proto2_file->FindMessageTypeByName("Proto2Msg");
  ASSERT_NE(proto2_msg, nullptr);
  const FieldDescriptor* proto2_group = proto2_msg->FindFieldByName("mygroup");
  ASSERT_NE(proto2_group, nullptr);
  EXPECT_EQ(FieldName(proto2_group), "myGroup");
  EXPECT_EQ(UnCamelCaseFieldName(FieldName(proto2_group), proto2_group),
            "MyGroup");

  FileDescriptorProto editions_file_proto;
  ASSERT_TRUE(TextFormat::ParseFromString(
      R"pb(
        name: "test_editions.proto"
        syntax: "editions"
        edition: EDITION_2023
        message_type {
          name: "SubMsg"
          field { name: "a" number: 1 label: LABEL_OPTIONAL type: TYPE_INT32 }
        }
        message_type {
          name: "Outer"
          nested_type {
            name: "GroupLike"
            field { name: "a" number: 1 label: LABEL_OPTIONAL type: TYPE_INT32 }
          }
          field {
            name: "grouplike"
            number: 1
            label: LABEL_OPTIONAL
            type: TYPE_MESSAGE
            type_name: ".Outer.GroupLike"
            options { features { message_encoding: DELIMITED } }
          }
          field {
            name: "delimited_field"
            number: 2
            label: LABEL_OPTIONAL
            type: TYPE_MESSAGE
            type_name: ".SubMsg"
            options { features { message_encoding: DELIMITED } }
          }
          field {
            name: "repeated_delimited"
            number: 3
            label: LABEL_REPEATED
            type: TYPE_MESSAGE
            type_name: ".SubMsg"
            options { features { message_encoding: DELIMITED } }
          }
          field {
            name: "id"
            number: 4
            label: LABEL_OPTIONAL
            type: TYPE_MESSAGE
            type_name: ".SubMsg"
            options { features { message_encoding: DELIMITED } }
          }
          field {
            name: "FooBar"
            number: 5
            label: LABEL_OPTIONAL
            type: TYPE_MESSAGE
            type_name: ".SubMsg"
            options { features { message_encoding: DELIMITED } }
          }
          field {
            name: "length_prefixed_field"
            number: 6
            label: LABEL_OPTIONAL
            type: TYPE_MESSAGE
            type_name: ".SubMsg"
          }
        }
      )pb",
      &editions_file_proto));
  const FileDescriptor* editions_file = pool.BuildFile(editions_file_proto);
  ASSERT_NE(editions_file, nullptr);
  const Descriptor* outer = editions_file->FindMessageTypeByName("Outer");
  ASSERT_NE(outer, nullptr);

  // Group-like DELIMITED field behaves like a proto2 group.
  const FieldDescriptor* group_like = outer->FindFieldByName("grouplike");
  ASSERT_NE(group_like, nullptr);
  ASSERT_EQ(group_like->type(), FieldDescriptor::TYPE_GROUP);
  ASSERT_TRUE(internal::cpp::IsGroupLike(*group_like));
  EXPECT_EQ(FieldName(group_like), "groupLike");
  EXPECT_EQ(UnCamelCaseFieldName(FieldName(group_like), group_like),
            "GroupLike");

  // Non-group-like DELIMITED fields still use GPBDataTypeGroup at runtime, so
  // UnCamelCaseFieldName must match -[GPBFieldDescriptor textFormatName]'s
  // capitalization path (forcing GPBFieldTextFormatNameCustom).
  const FieldDescriptor* delimited = outer->FindFieldByName("delimited_field");
  ASSERT_NE(delimited, nullptr);
  ASSERT_EQ(delimited->type(), FieldDescriptor::TYPE_GROUP);
  ASSERT_FALSE(internal::cpp::IsGroupLike(*delimited));
  EXPECT_EQ(FieldName(delimited), "delimitedField");
  EXPECT_EQ(UnCamelCaseFieldName(FieldName(delimited), delimited),
            "DelimitedField");

  const FieldDescriptor* repeated_delimited =
      outer->FindFieldByName("repeated_delimited");
  ASSERT_NE(repeated_delimited, nullptr);
  ASSERT_EQ(repeated_delimited->type(), FieldDescriptor::TYPE_GROUP);
  ASSERT_FALSE(internal::cpp::IsGroupLike(*repeated_delimited));
  EXPECT_EQ(FieldName(repeated_delimited), "repeatedDelimitedArray");
  EXPECT_EQ(
      UnCamelCaseFieldName(FieldName(repeated_delimited), repeated_delimited),
      "RepeatedDelimited");

  const FieldDescriptor* reserved_delimited = outer->FindFieldByName("id");
  ASSERT_NE(reserved_delimited, nullptr);
  ASSERT_EQ(reserved_delimited->type(), FieldDescriptor::TYPE_GROUP);
  ASSERT_FALSE(internal::cpp::IsGroupLike(*reserved_delimited));
  EXPECT_EQ(FieldName(reserved_delimited), "id_p");
  EXPECT_EQ(
      UnCamelCaseFieldName(FieldName(reserved_delimited), reserved_delimited),
      "Id");

  // Non-group-like DELIMITED field whose proto name already matches the
  // runtime's first-letter capitalization needs no custom TextFormat entry.
  const FieldDescriptor* capitalized_delimited =
      outer->FindFieldByName("FooBar");
  ASSERT_NE(capitalized_delimited, nullptr);
  ASSERT_EQ(capitalized_delimited->type(), FieldDescriptor::TYPE_GROUP);
  ASSERT_FALSE(internal::cpp::IsGroupLike(*capitalized_delimited));
  EXPECT_EQ(FieldName(capitalized_delimited), "fooBar");
  EXPECT_EQ(UnCamelCaseFieldName(FieldName(capitalized_delimited),
                                 capitalized_delimited),
            "FooBar");

  // Regular length-prefixed message field still un-camel-cases to snake_case.
  const FieldDescriptor* length_prefixed =
      outer->FindFieldByName("length_prefixed_field");
  ASSERT_NE(length_prefixed, nullptr);
  ASSERT_EQ(length_prefixed->type(), FieldDescriptor::TYPE_MESSAGE);
  EXPECT_EQ(FieldName(length_prefixed), "lengthPrefixedField");
  EXPECT_EQ(UnCamelCaseFieldName(FieldName(length_prefixed), length_prefixed),
            "length_prefixed_field");
}

// TODO: Should probably add some unittests for all the special cases
// of name mangling (class name, field name, enum names).  Rather than doing
// this with an ObjC test in the objectivec directory, we should be able to
// use src/google/protobuf/compiler/importer* (like other tests) to support a
// virtual file system to feed in protos, once we have the Descriptor tree, the
// tests could use the helper methods for generating names and validate the
// right things are happening.

}  // namespace

}  // namespace objectivec
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
