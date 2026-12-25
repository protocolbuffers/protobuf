// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/cpp/generator.h"

#include <memory>
#include <string>

#include "google/protobuf/descriptor.pb.h"
#include <gtest/gtest.h>
#include "absl/strings/escaping.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/substitute.h"
#include "google/protobuf/compiler/command_line_interface_tester.h"
#include "google/protobuf/cpp_features.pb.h"
#include "google/protobuf/cpp_file_options.pb.h"


namespace google {
namespace protobuf {
namespace compiler {
namespace cpp {
namespace {


class CppGeneratorTest : public CommandLineInterfaceTester {
 protected:
  CppGeneratorTest() {
    RegisterGenerator("--cpp_out", "--cpp_opt",
                      std::make_unique<CppGenerator>(), "C++ test generator");

    // Generate built-in protos.
    CreateTempFile(
        "google/protobuf/descriptor.proto",
        google::protobuf::DescriptorProto::descriptor()->file()->DebugString());
    CreateTempFile("google/protobuf/cpp_features.proto",
                   pb::CppFeatures::descriptor()->file()->DebugString());
    CreateTempFile(
        "google/protobuf/cpp_file_options.proto",
        pb::file::CppFileOptions::descriptor()->file()->DebugString());
  }
};

TEST_F(CppGeneratorTest, Basic) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto2";
    message Foo {
      optional int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, BasicError) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto2";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectErrorSubstring(
      "foo.proto:4:7: Expected \"required\", \"optional\", or \"repeated\"");
}

TEST_F(CppGeneratorTest, LegacyClosedEnumOnNonEnumField) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      int32 bar = 1 [features.(pb.cpp).legacy_closed_enum = true];
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectErrorSubstring(
      "Field Foo.bar specifies the legacy_closed_enum feature but has non-enum "
      "type.");
}

TEST_F(CppGeneratorTest, LegacyClosedEnum) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";

    enum TestEnum {
      TEST_ENUM_UNKNOWN = 0;
    }
    message Foo {
      TestEnum bar = 1 [features.(pb.cpp).legacy_closed_enum = true];
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectWarningSubstring(
      "foo.proto:9:16: warning: pb.CppFeatures.legacy_closed_enum has "
      "been deprecated in edition 2023:");
}

TEST_F(CppGeneratorTest, LegacyClosedEnumInherited) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).legacy_closed_enum = true;

    enum TestEnum {
      TEST_ENUM_UNKNOWN = 0;
    }
    message Foo {
      TestEnum bar = 1;
      int32 baz = 2;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectWarningSubstring(
      "foo.proto: warning: pb.CppFeatures.legacy_closed_enum has "
      "been deprecated in edition 2023");
}

TEST_F(CppGeneratorTest, LegacyClosedEnumImplicit) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).legacy_closed_enum = true;

    enum TestEnum {
      TEST_ENUM_UNKNOWN = 0;
    }
    message Foo {
      TestEnum bar = 1 [features.field_presence = IMPLICIT];
      int32 baz = 2;
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectErrorSubstring(
      "Field Foo.bar has a closed enum type with implicit presence.");
}

TEST_F(CppGeneratorTest, ValidRepeatedFieldLegacyClosedEnumImplicit) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).legacy_closed_enum = true;
    option features.field_presence = IMPLICIT;

    enum TestEnum {
      TEST_ENUM_UNKNOWN = 0;
    }
    message Foo {
      repeated TestEnum bar = 1;
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, ValidOneofFieldLegacyClosedEnumImplicit) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).legacy_closed_enum = true;
    option features.field_presence = IMPLICIT;

    enum TestEnum {
      TEST_ENUM_UNKNOWN = 0;
    }
    message Foo {
      oneof o {
        TestEnum bar = 1;
      }
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, AllowStringTypeForEdition2023) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      int32 bar = 1;
      bytes baz = 2 [features.(pb.cpp).string_type = CORD];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, ErrorsOnBothStringTypeAndCtype) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      int32 bar = 1;
      bytes baz = 2 [ctype = CORD, features.(pb.cpp).string_type = VIEW];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectErrorSubstring(
      "Foo.baz specifies both string_type and ctype which is not supported.");
}

TEST_F(CppGeneratorTest, StringTypeForCord) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      int32 bar = 1;
      bytes baz = 2 [features.(pb.cpp).string_type = CORD];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--experimental_editions foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, CtypeForCord) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2023";

    message Foo {
      int32 bar = 1;
      bytes baz = 2 [ctype = CORD];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, StringTypeForStringFieldsOnly) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      int32 bar = 1;
      int32 baz = 2 [features.(pb.cpp).string_type = CORD];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--experimental_editions foo.proto");

  ExpectErrorSubstring(
      "Field Foo.baz specifies string_type, but is not a string nor bytes "
      "field.");
}

TEST_F(CppGeneratorTest, StringTypeCordNotForExtension) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    import "google/protobuf/cpp_features.proto";

    message Foo {
      extensions 1 to max;
    }
    extend Foo {
      bytes bar = 1 [features.(pb.cpp).string_type = CORD];
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--experimental_editions foo.proto");

  ExpectErrorSubstring(
      "Extension bar specifies CORD string type which is not supported for "
      "extensions");
}

TEST_F(CppGeneratorTest, InheritedStringTypeCordNotForExtension) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).string_type = CORD;

    message Foo {
      extensions 1 to max;
    }
    extend Foo {
      bytes bar = 1;
    }
  )schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--experimental_editions foo.proto");

  ExpectNoErrors();
}

TEST_F(CppGeneratorTest, CtypeOnNonStringFieldTest) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "2023";
    message Foo {
      int32 bar = 1 [ctype=STRING];
    })schema");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");
  ExpectErrorSubstring(
      "Field Foo.bar specifies string_type, but is not a string nor bytes "
      "field.");
}

TEST_F(CppGeneratorTest, InvalidFullyQualifiedNamespace) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "UNSTABLE";
    import option "google/protobuf/cpp_file_options.proto";
    option (pb.file.cpp).namespace = "::foo::test";
    message Foo {
      int32 bar = 1;
    })schema");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir  "
      "--experimental_editions foo.proto");
  ExpectErrorSubstring("Namespace ::foo::test can not start with `::`.");
}


TEST_F(CppGeneratorTest, CtypeOnExtensionTest) {
  CreateTempFile("foo.proto",
                 R"schema(
    edition = "2023";
    message Foo {
      extensions 1 to max;
    }
    extend Foo {
      bytes bar = 1 [ctype=CORD];
    })schema");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");
  ExpectErrorSubstring(
      "Extension bar specifies CORD string type which is not supported for "
      "extensions");
}

TEST_F(CppGeneratorTest, DeprecatedEnumMessageIsNotSelfWarning) {
  CreateTempFile("foo.proto", R"schema(
    syntax = "proto3";
    message Result {
      enum Status {
        option deprecated = true;
        UNSET = 0;
        OK = 1;
        FAILED = 2;
      }
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring(
      "foo.pb.h",
      "PROTOBUF_IGNORE_DEPRECATION_START\n"
      "template <>\n"
      "internal::EnumTraitsT<::Result_Status_internal_data_>\n"
      "    internal::EnumTraitsImpl::value<::Result_Status>;\n"
      "PROTOBUF_IGNORE_DEPRECATION_STOP\n");
  ExpectFileContentContainsSubstring(
      "foo.pb.h",
      "PROTOBUF_IGNORE_DEPRECATION_START\n"
      "template <>\n"
      "struct is_proto_enum<::Result_Status> : std::true_type {};\n"
      "template <>\n"
      "inline const EnumDescriptor* PROTOBUF_NONNULL "
      "GetEnumDescriptor<::Result_Status>() {\n"
      "  return ::Result_Status_descriptor();\n"
      "}\n"
      "PROTOBUF_IGNORE_DEPRECATION_STOP\n");
}

TEST_F(CppGeneratorTest, DeprecatedNestedEnumValueImportIsNotSelfWarning) {
  // The class-scoped alias for a deprecated nested enum value initializes
  // itself from the deprecated enumerator, which would otherwise trigger
  // -Wdeprecated-declarations in code the user does not control. The alias
  // must be wrapped in the deprecation-suppression macros.
  // Regression test for protocolbuffers/protobuf#18205.
  CreateTempFile("foo.proto", R"schema(
    syntax = "proto3";
    message Result {
      enum Status {
        UNSET = 0;
        OK = 1 [deprecated = true];
        FAILED = 2;
      }
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring(
      "foo.pb.h",
      "PROTOBUF_IGNORE_DEPRECATION_START\n"
      "  [[deprecated]] static constexpr Status OK = Result_Status_OK;\n"
      "  PROTOBUF_IGNORE_DEPRECATION_STOP");
}

TEST_F(CppGeneratorTest, NonDeprecatedEnumValueImportHasNoSuppression) {
  // Enums without deprecated values must not emit suppression macros.
  CreateTempFile("foo.proto", R"schema(
    syntax = "proto3";
    message Result {
      enum Status {
        UNSET = 0;
        OK = 1;
      }
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentNotContainsSubstring("foo.pb.h",
                                        "PROTOBUF_IGNORE_DEPRECATION_START");
}

TEST_F(CppGeneratorTest, MapOptionsDeterministicSerialization) {
  CreateTempFile("map_option.proto",
                 absl::Substitute(
                     R"schema(
    syntax = "proto2";
    package test;
    import "$0";

    message MapOption {
      map<string, string> values = 1;
    }

    extend $1 {
      optional MapOption file_opt = 50000;
    }
    extend $2 {
      optional MapOption msg_opt = 50001;
    }
    extend $3 {
      optional MapOption field_opt = 50002;
    }
  )schema",
                     google::protobuf::FileOptions::descriptor()->file()->name(),
                     google::protobuf::FileOptions::descriptor()->full_name(),
                     google::protobuf::MessageOptions::descriptor()->full_name(),
                     google::protobuf::FieldOptions::descriptor()->full_name()));

  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto2";
    package test;
    import "map_option.proto";

    option (test.file_opt) = {
      values: [
        { key: "a", value: "1" },
        { key: "b", value: "2" },
        { key: "c", value: "3" },
        { key: "d", value: "4" }
      ]
    };

    message Foo {
      option (test.msg_opt) = {
        values: [
          { key: "x", value: "24" },
          { key: "y", value: "25" },
          { key: "z", value: "26" }
        ]
      };
      optional int32 bar = 1 [(test.field_opt) = {
        values: [
          { key: "m", value: "13" },
          { key: "n", value: "14" }
        ]
      }];
    }
  )schema");

  CreateTempDir("out1");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir/out1 "
      "foo.proto");
  ExpectNoErrors();
  std::string file_content1 = FileContents("out1/foo.pb.cc");

  CreateTempDir("out2");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir/out2 "
      "foo.proto");
  ExpectNoErrors();
  std::string file_content2 = FileContents("out2/foo.pb.cc");

  EXPECT_EQ(file_content1, file_content2);
}

constexpr char kGenericServicesProto[] = R"schema(
    syntax = "proto2";
    option cc_generic_services = true;
    message Foo {}
    service TestService {
      rpc Method(Foo) returns (Foo);
    })schema";

TEST_F(CppGeneratorTest, GenericServicesDefault) {
  CreateTempFile("foo.proto", kGenericServicesProto);

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectWarningSubstring("Generic services");
  ExpectFileContentNotContainsSubstring("foo.pb.cc", "TestService_Stub");
}

TEST_F(CppGeneratorTest, GenericServicesGeneratedWithLegacyOption) {
  CreateTempFile("foo.proto", kGenericServicesProto);

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--cpp_opt=allow_legacy_generic_services foo.proto");

  ExpectWarningSubstring("Generic services");
  ExpectFileContentContainsSubstring("foo.pb.cc", "TestService_Stub");
}

TEST_F(CppGeneratorTest, InlineAnnotationsKeepSameMetadata) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto2";
    message Foo {
      optional int32 bar = 1;
    })schema");

  // proto_h moves the annotated code from foo.pb.h to foo.proto.h, so this
  // covers both headers, with and without annotations.
  const std::string options =
      "proto_h,annotate_headers,annotation_pragma_name=pragma,"
      "annotation_guard_name=guard";
  CreateTempDir("separate");
  RunProtoc(absl::StrCat("protocol_compiler --proto_path=$tmpdir --cpp_out=",
                         options, ":$tmpdir/separate foo.proto"));
  ExpectNoErrors();
  // Seed the separate annotation files to detect if inline mode writes them.
  CreateTempFile("inline/foo.pb.h.meta", "placeholder");
  CreateTempFile("inline/foo.proto.h.meta", "placeholder");
  RunProtoc(absl::StrCat(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=", options,
      ",experimental_inline_annotations:$tmpdir/inline foo.proto"));
  ExpectNoErrors();

  for (const char* header : {"foo.pb.h", "foo.proto.h"}) {
    SCOPED_TRACE(header);
    const std::string info_path = absl::StrCat(header, ".meta");
    // The header is unchanged apart from a trailing comment that embeds the
    // annotations, which are no longer written to a separate file.
    EXPECT_EQ(FileContents(absl::StrCat("inline/", header)),
              absl::StrCat(FileContents(absl::StrCat("separate/", header)),
                           "// ", info_path, " ",
                           absl::Base64Escape(FileContents(
                               absl::StrCat("separate/", info_path))),
                           "\n"));
    ExpectFileContent(absl::StrCat("inline/", info_path), "placeholder");
  }
}

TEST_F(CppGeneratorTest, InlineAnnotationsIgnoredWithoutAnnotateHeaders) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto2";
    message Foo {
      optional int32 bar = 1;
    })schema");

  CreateTempDir("default");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir/default "
      "foo.proto");
  ExpectNoErrors();
  CreateTempDir("inline");
  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir "
      "--cpp_out=experimental_inline_annotations:$tmpdir/inline foo.proto");
  ExpectNoErrors();

  EXPECT_EQ(FileContents("inline/foo.pb.h"), FileContents("default/foo.pb.h"));
}

TEST_F(CppGeneratorTest, LiteEnumEntriesUseOffsetsInsteadOfPointers) {
  CreateTempFile("foo.proto", R"schema(
    syntax = "proto2";
    option optimize_for = LITE_RUNTIME;
    enum TestEnum {
      TEST_ENUM_ALPHA = 1;
      TEST_ENUM_MIN = -2147483648;
      TEST_ENUM_MAX = 2147483647;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring("foo.pb.cc",
                                     "EnumEntry TestEnum_entries[] = {");
  ExpectFileContentNotContainsSubstring("foo.pb.cc", "&TestEnum_names[");
  // Sorted lexicographically:
  // "TEST_ENUM_ALPHA" (0, 15), "TEST_ENUM_MAX" (15, 13),
  // "TEST_ENUM_MIN" (28, 13).
  ExpectFileContentContainsSubstring("foo.pb.cc", "{0u, 15u, 1},");
  ExpectFileContentContainsSubstring("foo.pb.cc", "{15u, 13u, 2147483647},");
  ExpectFileContentContainsSubstring("foo.pb.cc",
                                     "{28u, 13u, -2147483647 - 1},");
  ExpectFileContentContainsSubstring("foo.pb.cc",
                                     "TestEnum_entries, TestEnum_names,");
}

TEST_F(CppGeneratorTest, LiteEnumEdition2024StringViewUsesOffsets) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    option optimize_for = LITE_RUNTIME;
    enum TestEnum {
      TEST_ENUM_ZERO = 0;
      TEST_ENUM_ONE = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring("foo.pb.cc",
                                     "EnumEntry TestEnum_entries[] = {");
  ExpectFileContentNotContainsSubstring("foo.pb.cc", "&TestEnum_names[");
  // Sorted lexicographically:
  // "TEST_ENUM_ONE" (0, 13), "TEST_ENUM_ZERO" (13, 14).
  ExpectFileContentContainsSubstring("foo.pb.cc", "{0u, 13u, 1},");
  ExpectFileContentContainsSubstring("foo.pb.cc", "{13u, 14u, 0},");
  ExpectFileContentContainsSubstring("foo.pb.cc", ".name(TestEnum_names)");
}


TEST_F(CppGeneratorTest, ChunkyEnumCodegen) {
  CreateTempFile("foo.proto", R"schema(
    syntax = "proto2";
    enum ChunkyBoundaryEnum {
      NEG_MIN = -2147483648;
      NEG_NEXT = -2147483647;
      ZERO = 0;
      TWO = 2;
      POS_NEAR_MAX = 2147483646;
      POS_MAX = 2147483647;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring("foo.pb.h", "NameOfChunkyEnum<");
  ExpectFileContentContainsSubstring(
      "foo.pb.h",
      "{{-2147483647 - 1, -2147483647, 0}, {0, 2, 2}, "
      "{2147483646, 2147483647, 5}}");
}

TEST_F(CppGeneratorTest, ChunkyEnumChunkLimitBoundary) {
  auto make_enum = [](int num_chunks) {
    std::string proto = "syntax = \"proto2\";\nenum BoundaryEnum {\n";
    for (int i = 0; i < num_chunks; ++i) {
      proto += absl::Substitute("  V$0 = $1;\n", i, i * 100);
    }
    proto += "}\n";
    return proto;
  };

  CreateTempFile("eight.proto", make_enum(8));
  CreateTempFile("nine.proto", make_enum(9));

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir eight.proto");
  ExpectNoErrors();
  ExpectFileContentContainsSubstring("eight.pb.h", "NameOfChunkyEnum<");
  ExpectFileContentNotContainsSubstring("eight.pb.h", "NameOfEnum(");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir nine.proto");
  ExpectNoErrors();
  ExpectFileContentContainsSubstring("nine.pb.h", "NameOfEnum(");
  ExpectFileContentNotContainsSubstring("nine.pb.h", "NameOfChunkyEnum<");
}

TEST_F(CppGeneratorTest, ChunkyEnumTotalSizeAndValueCountBoundary) {
  // Two dense chunks separated by a large gap so dense cache is skipped.
  // First chunk has values 0, 2, ..., 510, 511 (span 512, 257 values).
  // Second chunk has 257 values: span 512 for total_size == 1024, or span 513
  // for total_size == 1025.
  auto make_two_chunk_enum = [](int second_chunk_end) {
    std::string proto = "syntax = \"proto2\";\nenum SizeBoundaryEnum {\n";
    for (int v = 0; v <= 510; v += 2) {
      proto += absl::Substitute("  A_$0 = $0;\n", v);
    }
    proto += "  A_511 = 511;\n";
    for (int v = 2000; v <= 2510; v += 2) {
      proto += absl::Substitute("  B_$0 = $0;\n", v);
    }
    proto += absl::Substitute("  B_END = $0;\n}\n", second_chunk_end);
    return proto;
  };

  CreateTempFile("size_1024.proto", make_two_chunk_enum(2511));
  CreateTempFile("size_1025.proto", make_two_chunk_enum(2512));

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "size_1024.proto");
  ExpectNoErrors();
  ExpectFileContentContainsSubstring("size_1024.pb.h", "NameOfChunkyEnum<");
  ExpectFileContentNotContainsSubstring("size_1024.pb.h", "NameOfEnum(");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "size_1025.proto");
  ExpectNoErrors();
  ExpectFileContentContainsSubstring("size_1025.pb.h", "NameOfEnum(");
  ExpectFileContentNotContainsSubstring("size_1025.pb.h", "NameOfChunkyEnum<");

  // total_values > 1024 must fall back even when total_size <= 1024 via
  // aliases.
  std::string alias_proto =
      "syntax = \"proto2\";\nenum AliasBoundaryEnum {\n  option allow_alias "
      "= true;\n";
  for (int i = 0; i < 1024; ++i) {
    alias_proto += absl::Substitute("  ALIAS_$0 = 0;\n", i);
  }
  alias_proto += "  FAR = 10000;\n}\n";
  CreateTempFile("aliases_1025.proto", alias_proto);

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "aliases_1025.proto");
  ExpectNoErrors();
  ExpectFileContentContainsSubstring("aliases_1025.pb.h", "NameOfEnum(");
  ExpectFileContentNotContainsSubstring("aliases_1025.pb.h",
                                        "NameOfChunkyEnum<");
}

TEST_F(CppGeneratorTest, ChunkyEnumStringViewReturnType) {
  CreateTempFile("foo.proto", R"schema(
    edition = "2024";
    import "google/protobuf/cpp_features.proto";
    option features.(pb.cpp).enum_name_uses_string_view = true;

    enum ChunkyEnum {
      CHUNKY_ZERO = 0;
      CHUNKY_ONE = 1;
      CHUNKY_FAR = 1000;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --cpp_out=$tmpdir "
      "--experimental_editions foo.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring(
      "foo.pb.h", "::absl::string_view ChunkyEnum_Name(ChunkyEnum value)");
  ExpectFileContentContainsSubstring("foo.pb.h", "NameOfChunkyEnum<");
}

}  // namespace
}  // namespace cpp
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
