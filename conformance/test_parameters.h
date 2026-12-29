// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_TEST_PARAMETERS_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_TEST_PARAMETERS_H__

#include <cstddef>
#include <string>
#include <vector>

#include "absl/base/nullability.h"
#include "google/protobuf/descriptor.h"

// Format-agnostic parameterization helpers shared across GoogleTest-based
// conformance suites (binary, JSON, and text format).  Deliberately gtest-free.

namespace google {
namespace protobuf {
namespace conformance {

// Returns all four TestAllTypes message types the conformance tests run over,
// in order: Proto3, Proto2, Editions_Proto3, Editions_Proto2.
//
//   const Descriptor* message_ =
//       PB_TEST_CHOOSE_VALUE(AllTestMessageTypes(), MessageTypeName);
//
// The editions variants are skipped at runtime by the ConformanceTest fixture
// when --maximum_edition doesn't cover them (see MessageUnderTest() in
// test_fixture.h).
std::vector<const Descriptor*> AllTestMessageTypes();

// Returns the proto3-style subset of AllTestMessageTypes(), in this order:
// Proto3, Editions_Proto3.  For tests whose expectations depend on proto3
// semantics, for example UTF-8 validation of string fields.
std::vector<const Descriptor*> Proto3TestMessageTypes();

// The proto2-semantics subset of AllTestMessageTypes() (Proto2 and
// Editions_Proto2), for tests of features proto3 does not have (groups,
// required fields, extensions, default values).
std::vector<const Descriptor*> Proto2TestMessageTypes();

// Printer for PB_TEST_CHOOSE_VALUE over message descriptors: returns the
// edition identifier of `message` (see GetEditionIdentifier() in naming.h)
// without its underscore: "Proto3", "Proto2", "EditionsProto3",
// "EditionsProto2", "Editions", "Edition2026", or "EditionUnstable".
std::string MessageTypeName(const Descriptor* absl_nonnull message,
                            size_t index);

}  // namespace conformance
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_TEST_PARAMETERS_H__
