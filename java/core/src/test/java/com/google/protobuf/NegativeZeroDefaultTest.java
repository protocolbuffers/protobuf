// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;

import com.google.protobuf.testing.Proto2Testing.Proto2NegativeZeroDefaults;
import com.google.protobuf.testing.Proto2Testing.Proto2NegativeZeroDefaultsOrBuilder;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/**
 * Verifies IEEE-754 negative zero (-0.0f / -0.0d) default values are preserved on unbuilt Builders
 * and built Messages (Full and Lite). Kept separate from GeneratedMessageTest so it can be excluded
 * from v25 compat tests.
 */
@RunWith(JUnit4.class)
public final class NegativeZeroDefaultTest {
  private static final int POS_ZERO_F_BITS = Float.floatToRawIntBits(0.0f);
  private static final int NEG_ZERO_F_BITS = Float.floatToRawIntBits(-0.0f);
  private static final long POS_ZERO_D_BITS = Double.doubleToRawLongBits(0.0d);
  private static final long NEG_ZERO_D_BITS = Double.doubleToRawLongBits(-0.0d);

  private static void assertDefaults(Proto2NegativeZeroDefaultsOrBuilder msg) {
    assertThat(Float.floatToRawIntBits(msg.getPosZeroF())).isEqualTo(POS_ZERO_F_BITS);
    assertThat(Float.floatToRawIntBits(msg.getNegZeroF())).isEqualTo(NEG_ZERO_F_BITS);
    assertThat(Double.doubleToRawLongBits(msg.getPosZeroD())).isEqualTo(POS_ZERO_D_BITS);
    assertThat(Double.doubleToRawLongBits(msg.getNegZeroD())).isEqualTo(NEG_ZERO_D_BITS);
  }

  @Test
  public void testNegativeZeroDefaultsPreservedOnBuilderAndMessage() throws Exception {
    assertDefaults(Proto2NegativeZeroDefaults.getDefaultInstance());
    assertDefaults(Proto2NegativeZeroDefaults.newBuilder());
    assertDefaults(Proto2NegativeZeroDefaults.newBuilder().build());
    assertDefaults(
        Proto2NegativeZeroDefaults.parseFrom(
            ByteString.EMPTY, ExtensionRegistryLite.getEmptyRegistry()));

    Proto2NegativeZeroDefaults.Builder builder =
        Proto2NegativeZeroDefaults.newBuilder()
            .setPosZeroF(1.0f)
            .setNegZeroF(1.0f)
            .setPosZeroD(1.0d)
            .setNegZeroD(1.0d);
    builder.clearNegZeroF().clearNegZeroD().clearPosZeroF().clearPosZeroD();
    assertDefaults(builder);

    builder.setNegZeroF(2.0f).setNegZeroD(2.0d).clear();
    assertDefaults(builder);
  }
}
