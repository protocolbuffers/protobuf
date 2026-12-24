// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/objectivec/generator.h"

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "google/protobuf/descriptor.pb.h"
#include <gtest/gtest.h>
#include "google/protobuf/compiler/command_line_interface_tester.h"

namespace google {
namespace protobuf {
namespace compiler {
namespace objectivec {
namespace {

class ObjectiveCGeneratorTest : public CommandLineInterfaceTester {
 protected:
  ObjectiveCGeneratorTest() {
    RegisterGenerator("--objc_out", "--objc_opt",
                      std::make_unique<ObjectiveCGenerator>(),
                      "Objective-C test generator");

    // Generate built-in protos.
    CreateTempFile(
        "google/protobuf/descriptor.proto",
        google::protobuf::DescriptorProto::descriptor()->file()->DebugString());
  }
};

TEST_F(ObjectiveCGeneratorTest, InvalidObjCClassPrefixRejected) {
  // The prefix is pasted straight into @interface/@implementation declarations
  // and into a C string literal, so without validation it can break out of
  // those constructs.
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto3";
    option objc_class_prefix = "A\";void pwn(){}//";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir foo.proto");

  ExpectErrorSubstring("Invalid 'option objc_class_prefix");
}

// The expected-prefixes machinery has two documented opt-outs: a path of "-"
// disables the checks entirely, and a file can be listed in
// expected_prefixes_suppressions. Neither may permit a prefix that can inject
// code into the generated sources, so the character check runs ahead of both.
TEST_F(ObjectiveCGeneratorTest,
       InvalidObjCClassPrefixRejectedWithExpectedPrefixesDisabled) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto3";
    option objc_class_prefix = "A\";void pwn(){}//";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=expected_prefixes_path=- foo.proto");

  ExpectErrorSubstring("Invalid 'option objc_class_prefix");
}

TEST_F(ObjectiveCGeneratorTest, InvalidObjCClassPrefixRejectedWhenSuppressed) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto3";
    option objc_class_prefix = "A\";void pwn(){}//";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=expected_prefixes_suppressions=foo.proto foo.proto");

  ExpectErrorSubstring("Invalid 'option objc_class_prefix");
}

TEST_F(ObjectiveCGeneratorTest, ValidObjCClassPrefixAccepted) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto3";
    option objc_class_prefix = "FOO";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(ObjectiveCGeneratorTest, ObjCClassPrefixWithUnderscoreAccepted) {
  CreateTempFile("foo.proto",
                 R"schema(
    syntax = "proto3";
    option objc_class_prefix = "My_App1";
    message Foo {
      int32 bar = 1;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir foo.proto");

  ExpectNoErrors();
}

TEST_F(ObjectiveCGeneratorTest,
       StripCustomOptionsRecognizesStandardDescriptorProtoPath) {
  CreateTempFile("custom_opts.proto",
                 R"schema(
    syntax = "proto2";
    import "google/protobuf/descriptor.proto";
    extend google.protobuf.MessageOptions {
      optional string my_custom_option = 50001;
    }
    message Regular {
      extensions 100 to 199;
    }
    extend Regular {
      optional string my_regular_extension = 100;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=strip_custom_options=yes,"
      "extension_generation_mode=c_function custom_opts.proto");

  ExpectNoErrors();
  ExpectFileContentNotContainsSubstring("CustomOpts.pbobjc.h",
                                        "MyCustomOption");
  ExpectFileContentNotContainsSubstring("CustomOpts.pbobjc.h",
                                        "myCustomOption");
  ExpectFileContentContainsSubstring("CustomOpts.pbobjc.h",
                                     "_extension_MyRegularExtension");
}

TEST_F(ObjectiveCGeneratorTest, EnumExtraTextFormatInfoEscapesTrigraphs) {
  // Construct an enum whose TextFormatDecodeData starts with bytes
  // [0x3f ('?'), 0x3f ('?'), 0x21 ('!'), 0x00]:
  // - 63 entries total (varint 0x3f)
  // - First entry at index 63 (varint 0x3f), where value name "a" has short
  //   name "A", producing op 0x21 (kOpFirstLower | 1) followed by NUL.
  std::string proto = "syntax = \"proto3\";\nenum TrigraphEnum {\n";
  for (int i = 0; i < 63; ++i) {
    proto += "  V" + std::to_string(i) + " = " + std::to_string(i) + ";\n";
  }
  proto += "  a = 63;\n";
  for (int i = 64; i < 126; ++i) {
    proto += "  e_" + std::to_string(i) + " = " + std::to_string(i) + ";\n";
  }
  proto += "}\n";

  CreateTempFile("trigraph.proto", proto);

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "trigraph.proto");

  ExpectNoErrors();
  ExpectFileContentContainsSubstring(
      "Trigraph.pbobjc.m",
      "static const char *extraTextFormatInfo = \"\\?\\?!\\000");
  ExpectFileContentNotContainsSubstring("Trigraph.pbobjc.m", "?\?!");
}

TEST_F(ObjectiveCGeneratorTest,
       MinimalImportsExcludesPublicDepsInSourceWithFwdDecls) {
  CreateTempFile("pub_dep.proto",
                 R"schema(
    syntax = "proto3";
    message PubMsg {
      int32 x = 1;
    })schema");
  CreateTempFile("priv_dep.proto",
                 R"schema(
    syntax = "proto3";
    message PrivMsg {
      int32 y = 1;
    })schema");
  CreateTempFile("main.proto",
                 R"schema(
    syntax = "proto3";
    import public "pub_dep.proto";
    import "priv_dep.proto";
    message MainMsg {
      PubMsg pub_msg = 1;
      PrivMsg priv_msg = 2;
    })schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=headers_use_forward_declarations=yes,"
      "generate_minimal_imports=yes main.proto");

  ExpectWarningSubstring("WARNING: headers_use_forward_declarations");
  ExpectFileContentContainsSubstring("Main.pbobjc.h",
                                     "#import \"PubDep.pbobjc.h\"");
  ExpectFileContentNotContainsSubstring("Main.pbobjc.h",
                                        "#import \"PrivDep.pbobjc.h\"");
  ExpectFileContentContainsSubstring("Main.pbobjc.m",
                                     "#import \"Main.pbobjc.h\"");
  ExpectFileContentContainsSubstring("Main.pbobjc.m",
                                     "#import \"PrivDep.pbobjc.h\"");
  ExpectFileContentNotContainsSubstring("Main.pbobjc.m",
                                        "#import \"PubDep.pbobjc.h\"");
}

class ScopedEnvVar {
 public:
  ScopedEnvVar(std::string name, const std::string& value)
      : name_(std::move(name)) {
    if (const char* old_value = std::getenv(name_.c_str())) {
      old_value_ = old_value;
    }
    Set(value);
  }

  ~ScopedEnvVar() {
    if (old_value_.has_value()) {
      Set(*old_value_);
    } else {
      Unset();
    }
  }

 private:
  void Set(const std::string& value) const {
#ifdef _WIN32
    _putenv_s(name_.c_str(), value.c_str());
#else
    setenv(name_.c_str(), value.c_str(), 1);
#endif
  }

  void Unset() const {
#ifdef _WIN32
    _putenv_s(name_.c_str(), "");
#else
    unsetenv(name_.c_str());
#endif
  }

  std::string name_;
  std::optional<std::string> old_value_;
};

TEST_F(ObjectiveCGeneratorTest, MultiSourceGenerationRejectsBundledProtoFile) {
  CreateTempFile("google/protobuf/empty.proto",
                 R"schema(
    syntax = "proto3";
    package google.protobuf;
    option objc_class_prefix = "GPB";
    message Empty {})schema");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=extension_generation_mode=c_function,"
      "experimental_multi_source_generation=all google/protobuf/empty.proto");
  ExpectErrorSubstring(
      "experimental_multi_source_generation is not supported for bundled proto "
      "file: google/protobuf/empty.proto");

  RunProtoc(
      "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
      "--objc_opt=extension_generation_mode=c_function,"
      "experimental_multi_source_generation=extensions_only "
      "google/protobuf/empty.proto");
  ExpectErrorSubstring(
      "experimental_multi_source_generation is not supported for bundled proto "
      "file: google/protobuf/empty.proto");

  {
    ScopedEnvVar headers_only("GPB_OBJC_HEADERS_ONLY", "1");
    RunProtoc(
        "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
        "--objc_opt=extension_generation_mode=c_function,"
        "experimental_multi_source_generation=all google/protobuf/empty.proto");
    ExpectNoErrors();
    ExpectFileContentContainsSubstring("google/protobuf/Empty.pbobjc.h",
                                       "@interface GPBEmpty");
  }

  CreateTempFile("skip_impls.txt", "google/protobuf/empty.proto\n");
  {
    ScopedEnvVar skip_impls("GPB_OBJC_SKIP_IMPLS_FILE",
                            temp_directory() + "/skip_impls.txt");
    RunProtoc(
        "protocol_compiler --proto_path=$tmpdir --objc_out=$tmpdir "
        "--objc_opt=extension_generation_mode=c_function,"
        "experimental_multi_source_generation=all google/protobuf/empty.proto");
    ExpectNoErrors();
    ExpectFileContentContainsSubstring("google/protobuf/Empty.pbobjc.h",
                                       "@interface GPBEmpty");
  }
}

}  // namespace
}  // namespace objectivec
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
