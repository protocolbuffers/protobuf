// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef GOOGLE_PROTOBUF_CONFORMANCE_MESSAGE_TYPE_FIXTURES_H__
#define GOOGLE_PROTOBUF_CONFORMANCE_MESSAGE_TYPE_FIXTURES_H__

#include "absl/base/nullability.h"
#include "conformance/test_fixture.h"
#include "conformance/test_parameters.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/testing/protobuf_test.h"

// Fixtures for conformance tests that know which message type they exercise.
// They report the message type through ConformanceTest::MessageUnderTest().
// The base SetUp() then skips the test when --maximum_edition doesn't cover
// the message's edition, so test bodies never have to gate themselves.
//
// Suites parameterized over more than the message type choose every value,
// including the message type, with PB_TEST_CHOOSE_VALUE (see protobuf_test.h):
// they derive from ConformanceTest and override MessageUnderTest() themselves.

namespace google {
namespace protobuf {
namespace conformance {

// The fixture for conformance tests parameterized over all four TestAllTypes
// message types (AllTestMessageTypes()).  Give each group its own suite name
// with a type alias and define its tests with PB_TEST_F:
//
//   using FooTest = MessageTypeConformanceTest;
//
//   PB_TEST_F(FooTest, Bar) {
//     EXPECT_THAT(Testee("Bar").ParseBinary(message(), ...).Discard(),
//                 Yields(IsParseError()));
//   }
class MessageTypeConformanceTest : public ConformanceTest {
 protected:
  PB_TEST_FIXTURE_BASE();

  const Descriptor* absl_nonnull message() const { return message_; }

 private:
  const Descriptor* absl_nullable MessageUnderTest() const override {
    return message_;
  }

  const Descriptor* absl_nonnull message_ =
      PB_TEST_CHOOSE_VALUE(AllTestMessageTypes(), MessageTypeName);
};

// Like MessageTypeConformanceTest, over Proto3TestMessageTypes() only.
class Proto3MessageTypeConformanceTest : public ConformanceTest {
 protected:
  PB_TEST_FIXTURE_BASE();

  const Descriptor* absl_nonnull message() const { return message_; }

 private:
  const Descriptor* absl_nullable MessageUnderTest() const override {
    return message_;
  }

  const Descriptor* absl_nonnull message_ =
      PB_TEST_CHOOSE_VALUE(Proto3TestMessageTypes(), MessageTypeName);
};

// Like MessageTypeConformanceTest, over Proto2TestMessageTypes() only.
class Proto2MessageTypeConformanceTest : public ConformanceTest {
 protected:
  PB_TEST_FIXTURE_BASE();

  const Descriptor* absl_nonnull message() const { return message_; }

 private:
  const Descriptor* absl_nullable MessageUnderTest() const override {
    return message_;
  }

  const Descriptor* absl_nonnull message_ =
      PB_TEST_CHOOSE_VALUE(Proto2TestMessageTypes(), MessageTypeName);
};

// The fixture for conformance tests that only exist for
// TestAllTypesEdition2023, such as extensions and delimited fields.  Like
// MessageTypeConformanceTest, alias it per group:
//
//   using DelimitedExtensionTest = Edition2023ConformanceTest;
class Edition2023ConformanceTest : public ConformanceTest {
 protected:
  static const Descriptor* absl_nonnull message();

 private:
  const Descriptor* absl_nullable MessageUnderTest() const override {
    return message();
  }
};

}  // namespace conformance
}  // namespace protobuf
}  // namespace google

#endif  // GOOGLE_PROTOBUF_CONFORMANCE_MESSAGE_TYPE_FIXTURES_H__
