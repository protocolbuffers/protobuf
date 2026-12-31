// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "conformance/message_type_fixtures.h"

#include "absl/base/nullability.h"
#include "conformance/test_protos/test_messages_edition2023.pb.h"
#include "google/protobuf/descriptor.h"

namespace google {
namespace protobuf {
namespace conformance {

const Descriptor* absl_nonnull Edition2023ConformanceTest::message() {
  return protobuf_test_messages::editions::TestAllTypesEdition2023::
      descriptor();
}

}  // namespace conformance
}  // namespace protobuf
}  // namespace google
