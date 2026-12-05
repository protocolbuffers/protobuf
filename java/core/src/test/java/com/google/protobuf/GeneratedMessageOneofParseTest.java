// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;

import proto2_unittest.UnittestProto.TestOneof2;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/**
 * Unit test for GeneratedMessage oneof parsing behavior. This is only in a separate file from
 * GeneratedMessageTest so it can be excluded from the v25 compat test.
 */
@RunWith(JUnit4.class)
public final class GeneratedMessageOneofParseTest {

  @Test
  public void testOneofParseMessage_afterOtherCaseSet_doesNotRestoreOldValue() throws Exception {
    // Concatenated encodings are merged: foo_message is set, then replaced by foo_int, then set
    // again to an empty message. The final foo_message must be empty.
    ByteString serialized =
        TestOneof2.newBuilder()
            .setFooMessage(TestOneof2.NestedMessage.newBuilder().setMooInt(234))
            .build()
            .toByteString()
            .concat(TestOneof2.newBuilder().setFooInt(123).build().toByteString())
            .concat(
                TestOneof2.newBuilder()
                    .setFooMessage(TestOneof2.NestedMessage.getDefaultInstance())
                    .build()
                    .toByteString());

    assertThat(TestOneof2.parseFrom(serialized, ExtensionRegistry.getEmptyRegistry()))
        .isEqualTo(
            TestOneof2.newBuilder()
                .setFooMessage(TestOneof2.NestedMessage.getDefaultInstance())
                .build());
  }
}
