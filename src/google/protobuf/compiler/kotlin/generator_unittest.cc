// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/kotlin/generator.h"

#include <memory>

#include <gtest/gtest.h>
#include "google/protobuf/compiler/command_line_interface_tester.h"

namespace google {
namespace protobuf {
namespace compiler {
namespace kotlin {
namespace {

class KotlinGeneratorTest : public CommandLineInterfaceTester {
 protected:
  KotlinGeneratorTest() {
    RegisterGenerator("--kotlin_out", "--kotlin_opt",
                      std::make_unique<KotlinGenerator>(),
                      "Kotlin test generator");
  }
};

TEST_F(KotlinGeneratorTest, KdocTripleBackticksInComment) {
  CreateTempFile("kdoc_fence.proto",
                 "syntax = \"proto3\";\n"
                 "package bar;\n"
                 "option java_package = \"com.example.bar\";\n"
                 "// Example:\n"
                 "// ```\n"
                 "// foo = 1\n"
                 "// ```\n"
                 "message Foo {\n"
                 "  int32 foo = 1;\n"
                 "}\n");

  RunProtoc(
      "protocol_compiler --kotlin_out=$tmpdir -I$tmpdir "
      "$tmpdir/kdoc_fence.proto");
  ExpectNoErrors();

  ExpectFileContentContainsSubstring("com/example/bar/FooKt.kt",
                                     "/**\n"
                                     " * ````\n"
                                     " * Example:\n"
                                     " * ```\n"
                                     " * foo = 1\n"
                                     " * ```\n"
                                     " * ````\n"
                                     " *\n"
                                     " * Protobuf type `bar.Foo`\n"
                                     " */\n");
}

TEST_F(KotlinGeneratorTest, KdocFenceBoundaryCases) {
  CreateTempFile("kdoc_fence_bounds.proto",
                 "syntax = \"proto3\";\n"
                 "package bar;\n"
                 "option java_package = \"com.example.bar\";\n"
                 "// Plain comment without backticks.\n"
                 "message Plain {\n"
                 "  int32 x = 1 [deprecated = true];\n"
                 "}\n"
                 "// Inline `code` and ``pair``.\n"
                 "message InlineBackticks {\n"
                 "  int32 x = 1;\n"
                 "}\n"
                 "// Four backticks: ````\n"
                 "message FourBackticks {\n"
                 "  int32 x = 1;\n"
                 "}\n");

  RunProtoc(
      "protocol_compiler --kotlin_out=$tmpdir -I$tmpdir "
      "$tmpdir/kdoc_fence_bounds.proto");
  ExpectNoErrors();

  ExpectFileContentContainsSubstring("com/example/bar/PlainKt.kt",
                                     "/**\n"
                                     " * ```\n"
                                     " * Plain comment without backticks.\n"
                                     " * ```\n"
                                     " *\n"
                                     " * Protobuf type `bar.Plain`\n"
                                     " */\n");
  // Exercises BlockTagWriter's zero-tag path (CLEARER, builder=false,
  // kdoc=true): no blank `*` separator line and no `@deprecated` tag.
  ExpectFileContentContainsSubstring(
      "com/example/bar/PlainKt.kt",
      "    /**\n"
      "     * `int32 x = 1 [deprecated = true];`\n"
      "     */\n"
      "    public fun clearX() {\n");
  ExpectFileContentContainsSubstring("com/example/bar/InlineBackticksKt.kt",
                                     "/**\n"
                                     " * ```\n"
                                     " * Inline `code` and ``pair``.\n"
                                     " * ```\n"
                                     " *\n"
                                     " * Protobuf type `bar.InlineBackticks`\n"
                                     " */\n");
  ExpectFileContentContainsSubstring("com/example/bar/FourBackticksKt.kt",
                                     "/**\n"
                                     " * `````\n"
                                     " * Four backticks: ````\n"
                                     " * `````\n"
                                     " *\n"
                                     " * Protobuf type `bar.FourBackticks`\n"
                                     " */\n");
}

TEST_F(KotlinGeneratorTest, KdocPreservesIndentation) {
  CreateTempFile("kdoc_indent.proto",
                 "syntax = \"proto3\";\n"
                 "package bar;\n"
                 "option java_package = \"com.example.bar\";\n"
                 "//   Top-level line.\n"
                 "//\n"
                 "//     Indented line.\n"
                 "message Indented {\n"
                 "  int32 x = 1;\n"
                 "}\n");

  RunProtoc(
      "protocol_compiler --kotlin_out=$tmpdir -I$tmpdir "
      "$tmpdir/kdoc_indent.proto");
  ExpectNoErrors();

  ExpectFileContentContainsSubstring("com/example/bar/IndentedKt.kt",
                                     "/**\n"
                                     " * ```\n"
                                     " * Top-level line.\n"
                                     " *\n"
                                     " *   Indented line.\n"
                                     " * ```\n"
                                     " *\n"
                                     " * Protobuf type `bar.Indented`\n"
                                     " */\n");
}

TEST_F(KotlinGeneratorTest, KdocRepeatedOpenEnumAdderThrows) {
  CreateTempFile("kdoc_enum.proto",
                 "syntax = \"proto3\";\n"
                 "package bar;\n"
                 "option java_package = \"com.example.bar\";\n"
                 "enum MyEnum {\n"
                 "  MY_ENUM_UNSPECIFIED = 0;\n"
                 "}\n"
                 "message Foo {\n"
                 "  repeated MyEnum items = 1;\n"
                 "}\n");

  RunProtoc(
      "protocol_compiler --kotlin_out=$tmpdir -I$tmpdir "
      "$tmpdir/kdoc_enum.proto");
  ExpectNoErrors();

  ExpectFileContentContainsSubstring(
      "com/example/bar/FooKt.kt",
      "    /**\n"
      "     * `repeated .bar.MyEnum items = 1;`\n"
      "     *\n"
      "     * @param value The items to add.\n"
      "     * @throws IllegalArgumentException if UNRECOGNIZED is provided.\n"
      "     */\n"
      "    @kotlin.jvm.JvmSynthetic\n"
      "@kotlin.jvm.JvmName(\"addItems\")\n"
      "    public fun com.google.protobuf.kotlin.DslList<");
}

}  // namespace
}  // namespace kotlin
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
