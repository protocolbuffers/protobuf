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

  // TODO: Inner ``` prematurely closes the outer KDoc code fence;
  // use a longer fence (e.g. ````) when the comment contains backtick runs.
  ExpectFileContentContainsSubstring("com/example/bar/FooKt.kt",
                                     "/**\n"
                                     " * ```\n"
                                     " * Example:\n"
                                     " * ```\n"
                                     " * foo = 1\n"
                                     " * ```\n"
                                     " * ```\n"
                                     " *\n"
                                     " * Protobuf type `bar.Foo`\n"
                                     " */\n");
}

}  // namespace
}  // namespace kotlin
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
