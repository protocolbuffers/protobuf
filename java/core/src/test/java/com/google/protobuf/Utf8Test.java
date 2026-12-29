// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static com.google.common.truth.Truth.assertWithMessage;
import static org.junit.Assert.assertThrows;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Random;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

@RunWith(JUnit4.class)
public class Utf8Test {
  private static final int NUM_CHARS = 16384;

  private static final Utf8.Processor mobileProcessor = new Utf8.MobileProcessor();
  private static final Utf8.Processor serverProcessor = new Utf8.ServerProcessor();

  @Test
  public void testEncode() {
    assertEncoding(randomString(0x80));
    assertEncoding(randomString(0x90));
    assertEncoding(randomString(0x800));
    assertEncoding(randomString(0x10000));
    assertEncoding(randomString(0x10ffff));
  }

  @Test
  public void testEncode_insufficientSpace() {
    assertEncoding_insufficientSpace(randomString(0x80));
    assertEncoding_insufficientSpace(randomString(0x90));
    assertEncoding_insufficientSpace(randomString(0x800));
    assertEncoding_insufficientSpace(randomString(0x10000));
    assertEncoding_insufficientSpace(randomString(0x10ffff));
  }

  @Test
  public void testValid() {
    assertIsValid(new byte[] {(byte) 0xE0, (byte) 0xB9, (byte) 0x96}, true);
    assertIsValid(new byte[] {(byte) 0xF0, (byte) 0xB2, (byte) 0x83, (byte) 0xBC}, true);
  }

  @Test
  public void testOverlongIsInvalid() {
    assertIsValid(new byte[] {(byte) 0xC0, (byte) 0x81}, false);
    assertIsValid(new byte[] {(byte) 0xE0, (byte) 0x81, (byte) 0x81}, false);
    assertIsValid(new byte[] {(byte) 0xF0, (byte) 0x81, (byte) 0x81, (byte) 0x81}, false);
  }

  @Test
  public void testMaxCodepointExceeded() {
    // byte1 > 0xF4
    assertIsValid(new byte[] {(byte) 0xF5, (byte) 0x81, (byte) 0x81, (byte) 0x81}, false);
  }

  @Test
  public void testInvalidSurrogateCodepoint() {
    assertIsValid(new byte[] {(byte) 0xED, (byte) 0xA1, (byte) 0x81}, false);

    // byte1 == 0xF0 && byte2 < 0x90
    assertIsValid(new byte[] {(byte) 0xF0, (byte) 0x81, (byte) 0x81, (byte) 0x81}, false);
    // byte1 == 0xF4 && byte2 > 0x8F
    assertIsValid(new byte[] {(byte) 0xF4, (byte) 0x90, (byte) 0x81, (byte) 0x81}, false);
  }

  @Test
  public void testDecodeOverlongIsInvalid() {
    // Modified UTF-8 NUL and overlong ASCII / 2-byte / 3-byte / 4-byte encodings.
    assertDecodeInvalid(new byte[] {(byte) 0xC0, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xC0, (byte) 0x81});
    assertDecodeInvalid(new byte[] {(byte) 0xC0, (byte) 0xAF});
    assertDecodeInvalid(new byte[] {(byte) 0xC1, (byte) 0xBF});
    assertDecodeInvalid(new byte[] {(byte) 0xE0, (byte) 0x80, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xE0, (byte) 0x80, (byte) 0xAF});
    assertDecodeInvalid(new byte[] {(byte) 0xE0, (byte) 0x9F, (byte) 0xBF});
    assertDecodeInvalid(new byte[] {(byte) 0xF0, (byte) 0x80, (byte) 0x80, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xF0, (byte) 0x80, (byte) 0x80, (byte) 0xAF});
    assertDecodeInvalid(new byte[] {(byte) 0xF0, (byte) 0x8F, (byte) 0xBF, (byte) 0xBF});
  }

  @Test
  public void testDecodeSurrogateIsInvalid() {
    // Single UTF-8-encoded surrogates (U+D800..U+DFFF).
    assertDecodeInvalid(new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xED, (byte) 0xA1, (byte) 0x81});
    assertDecodeInvalid(new byte[] {(byte) 0xED, (byte) 0xB0, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xED, (byte) 0xBF, (byte) 0xBF});

    // 6-byte CESU-8 surrogate pair.
    assertDecodeInvalid(
        new byte[] {(byte) 0xED, (byte) 0xA0, (byte) 0x80, (byte) 0xED, (byte) 0xB0, (byte) 0x80});
  }

  @Test
  public void testDecodeMaxCodepointExceeded() {
    // U+110000 (first codepoint past U+10FFFF) and byte1 > 0xF4.
    assertDecodeInvalid(new byte[] {(byte) 0xF4, (byte) 0x90, (byte) 0x80, (byte) 0x80});
    assertDecodeInvalid(new byte[] {(byte) 0xF5, (byte) 0x81, (byte) 0x81, (byte) 0x81});
  }

  @Test
  public void testDecodeReplacementCharacterIsValid() throws Exception {
    for (String expected : new String[] {"\uFFFD", "a\uFFFDb", "\uFFFD\uFFFD"}) {
      byte[] bytes = expected.getBytes(StandardCharsets.UTF_8);
      assertThat(Utf8.decodeUtf8(bytes, 0, bytes.length)).isEqualTo(expected);
      assertThat(Utf8.decodeUtf8(ByteBuffer.wrap(bytes), 0, bytes.length)).isEqualTo(expected);
      ByteBuffer direct = ByteBuffer.allocateDirect(bytes.length);
      direct.put(bytes);
      direct.flip();
      assertThat(Utf8.decodeUtf8(direct, 0, bytes.length)).isEqualTo(expected);
    }

    // Valid slice containing U+FFFD surrounded by invalid UTF-8 bytes outside slice bounds.
    byte[] valid = "a\uFFFDb".getBytes(StandardCharsets.UTF_8);
    byte[] padded = new byte[valid.length + 2];
    padded[0] = (byte) 0xC0;
    System.arraycopy(valid, 0, padded, 1, valid.length);
    padded[padded.length - 1] = (byte) 0xFF;
    assertThat(Utf8.decodeUtf8(padded, 1, valid.length)).isEqualTo("a\uFFFDb");
  }

  @Test
  public void testEncode_offsetPlusLengthExceeded_server() {
    byte[] out = new byte[16];
    assertEncodeNaiveThrowsOutOfBounds(serverProcessor, "hello", out, 10, 2);
    assertThat(out).isEqualTo(new byte[16]);
  }

  @Test
  public void testEncode_offsetPlusLengthExceeded_mobileUnpairedSurrogate() {
    byte[] mobileOut = new byte[16];
    assertEncodeNaiveThrowsOutOfBounds(mobileProcessor, "a\uD800bc", mobileOut, 10, 2);
    assertThat(Arrays.copyOfRange(mobileOut, 12, mobileOut.length)).isEqualTo(new byte[4]);
  }

  @Test
  public void testEncode_offsetPlusLengthExceeded_mobileUnpairedSurrogateHeadroom() {
    byte[] mobileOut = new byte[16];
    // Remaining length 4 enters Utf8.java's j <= limit - 4 fallback to encodeUtf8Naive.
    assertEncodeNaiveThrowsOutOfBounds(mobileProcessor, "\uD800bcde", mobileOut, 10, 4);
    assertThat(mobileOut).isEqualTo(new byte[16]);
  }

  @Test
  public void testEncode_offsetPlusLengthExceeded_heapByteBufferPositioned() {
    byte[] bufBacking = new byte[16];
    ByteBuffer positioned = ByteBuffer.wrap(bufBacking, 10, 2);
    assertEncodeByteBufferThrowsOutOfBounds("hello", positioned);
    // Android MobileProcessor writes up to limit (indices 10..11) before throwing; verify beyond.
    assertThat(Arrays.copyOfRange(bufBacking, 12, bufBacking.length)).isEqualTo(new byte[4]);
  }

  @Test
  public void testEncode_offsetPlusLengthExceeded_heapByteBufferSlicedOffset() {
    byte[] bufBacking = new byte[16];
    ByteBuffer sliced = ByteBuffer.wrap(bufBacking, 10, 2).slice();
    assertEncodeByteBufferThrowsOutOfBounds("hello", sliced);
    // Android MobileProcessor writes up to limit (indices 10..11) before throwing; verify beyond.
    assertThat(Arrays.copyOfRange(bufBacking, 12, bufBacking.length)).isEqualTo(new byte[4]);
  }

  private static void assertEncodeByteBufferThrowsOutOfBounds(String in, ByteBuffer out) {
    try {
      Utf8.encodeUtf8(in, out);
      assertWithMessage("Expected ArrayIndexOutOfBoundsException").fail();
    } catch (ArrayIndexOutOfBoundsException expected) {
      assertThat(expected)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }
  }

  @Test
  public void testEncode_largeLengthWithinBackingArray_succeeds() {
    byte[] out = new byte[20];
    int offset = 5;
    int end = serverProcessor.encodeUtf8("a\u00e9", out, offset, Integer.MAX_VALUE);
    assertThat(end).isEqualTo(offset + 3);
    assertThat(Arrays.copyOfRange(out, offset, end))
        .isEqualTo("a\u00e9".getBytes(StandardCharsets.UTF_8));
  }

  @Test
  public void testEncode_largeLengthExceedsBackingArray_throws() {
    byte[] tight = new byte[10];
    assertEncodeNaiveThrowsOutOfBounds(serverProcessor, "aa\u00e9", tight, 7, 100);
    assertThat(tight).isEqualTo(new byte[10]);
  }

  @Test
  public void testEncode_emptyAtExactArrayEnd_returnsEndOffset() {
    byte[] out = new byte[16];
    assertThat(serverProcessor.encodeUtf8("", out, out.length, 0)).isEqualTo(out.length);
  }

  @Test
  public void testEncode_outOfRangeOffset_throws() {
    byte[] out = new byte[16];
    for (int badOffset : new int[] {-1, Integer.MIN_VALUE, 17, Integer.MAX_VALUE}) {
      for (String input : new String[] {"", "hello"}) {
        assertEncodeNaiveThrowsOutOfBounds(serverProcessor, input, out, badOffset, 10);
        assertThat(out).isEqualTo(new byte[16]);
      }
    }
  }

  @Test
  public void testEncode_negativeLength_throws() {
    byte[] out = new byte[16];
    for (int offset : new int[] {0, 10}) {
      assertEncodeNaiveThrowsOutOfBounds(serverProcessor, "", out, offset, -1);
    }
  }

  @Test
  public void testEncode_insufficientSpace_betweenUtf16AndUtf8Length() {
    String[] samples = {
      "abc\u00e9", "abc\u4e2d", "\uD83D\uDE00ab", "abcdefghijklmnopqrstuvwx\u4e2d",
    };
    for (String s : samples) {
      byte[] expected = s.getBytes(StandardCharsets.UTF_8);
      for (int cap = s.length(); cap < expected.length; cap++) {
        for (Utf8.Processor proc : new Utf8.Processor[] {mobileProcessor, serverProcessor}) {
          byte[] arr = new byte[cap + 12];
          assertEncodeNaiveThrowsOutOfBounds(proc, s, arr, 4, cap);
        }
      }
    }
  }

  private static void assertEncodeNaiveThrowsOutOfBounds(
      Utf8.Processor processor, String in, byte[] out, int offset, int length) {
    try {
      int unused = processor.encodeUtf8(in, out, offset, length);
      assertWithMessage("Expected ArrayIndexOutOfBoundsException").fail();
    } catch (ArrayIndexOutOfBoundsException expected) {
      assertThat(expected)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }
  }

  private static String randomString(int maxCodePoint) {
    final long seed = 99;
    final Random rnd = new Random(seed);
    StringBuilder sb = new StringBuilder();
    for (int j = 0; j < NUM_CHARS; j++) {
      int codePoint;
      do {
        codePoint = rnd.nextInt(maxCodePoint);
      } while (Character.isSurrogate((char) codePoint));
      sb.appendCodePoint(codePoint);
    }
    return sb.toString();
  }

  private static void assertIsValid(byte[] data, boolean valid) {
    assertWithMessage("isValidUtf8[ARRAY]")
        .that(Utf8.isValidUtf8(data, 0, data.length))
        .isEqualTo(valid);

    ByteBuffer buffer = ByteBuffer.wrap(data);
    assertWithMessage("isValidUtf8[NIO_HEAP]")
        .that(Utf8.isValidUtf8(buffer))
        .isEqualTo(valid);

    // Direct buffers.
    buffer = ByteBuffer.allocateDirect(data.length);
    buffer.put(data);
    buffer.flip();
    assertWithMessage("isValidUtf8[NIO_DIRECT]")
        .that(Utf8.isValidUtf8(buffer))
        .isEqualTo(valid);
  }

  private static void assertDecodeInvalid(byte[] data) {
    assertThrows(
        InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(data, 0, data.length));

    byte[] padded = new byte[data.length + 5];
    padded[0] = 'a';
    padded[1] = 'b';
    padded[2] = 'c';
    padded[3] = 'd';
    System.arraycopy(data, 0, padded, 4, data.length);
    padded[padded.length - 1] = 'e';
    assertThrows(
        InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(padded, 4, data.length));
    assertThrows(
        InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(padded, 0, padded.length));

    ByteBuffer heap = ByteBuffer.wrap(data);
    assertThrows(
        InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(heap, 0, data.length));

    ByteBuffer direct = ByteBuffer.allocateDirect(data.length);
    direct.put(data);
    direct.flip();
    assertThrows(
        InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(direct, 0, data.length));
  }

  private static void assertEncoding(String message) {
    byte[] expected = message.getBytes(StandardCharsets.UTF_8);
    byte[] output = encodeToByteArray(message, expected.length, mobileProcessor);
    assertWithMessage("encodeUtf8[ARRAY]")
        .that(output).isEqualTo(expected);

    output = encodeToByteArray(message, expected.length, serverProcessor);
    assertWithMessage("encodeUtf8[ARRAY_UNSAFE]")
        .that(output).isEqualTo(expected);

    output = encodeToByteBuffer(message, expected.length, false, mobileProcessor);
    assertWithMessage("encodeUtf8[NIO_HEAP]")
        .that(output).isEqualTo(expected);

    output = encodeToByteBuffer(message, expected.length, true, mobileProcessor);
    assertWithMessage("encodeUtf8[NIO_DEFAULT]")
        .that(output).isEqualTo(expected);

    output = encodeToByteBuffer(message, expected.length, true, serverProcessor);
    assertWithMessage("encodeUtf8[NIO_UNSAFE]")
        .that(output).isEqualTo(expected);
  }

  private void assertEncoding_insufficientSpace(String message) {
    final int length = message.length() - 1;
    Class<ArrayIndexOutOfBoundsException> clazz = ArrayIndexOutOfBoundsException.class;

    try {
      encodeToByteArray(message, length, mobileProcessor);
      assertWithMessage("Expected " + clazz.getSimpleName()).fail();
    } catch (Throwable t) {
      // Expected
      assertThat(t).isInstanceOf(clazz);
      assertThat(t)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }

    try {
      encodeToByteArray(message, length, serverProcessor);
      assertWithMessage("Expected " + clazz.getSimpleName()).fail();
    } catch (Throwable t) {
      assertThat(t).isInstanceOf(clazz);
      assertThat(t)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }

    try {
      encodeToByteBuffer(message, length, false, mobileProcessor);
      assertWithMessage("Expected " + clazz.getSimpleName()).fail();
    } catch (Throwable t) {
      // Expected
      assertThat(t).isInstanceOf(clazz);
      assertThat(t)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }

    try {
      encodeToByteBuffer(message, length, true, mobileProcessor);
      assertWithMessage("Expected " + clazz.getSimpleName()).fail();
    } catch (Throwable t) {
      // Expected
      assertThat(t).isInstanceOf(clazz);
      assertThat(t)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }

    try {
      encodeToByteBuffer(message, length, true, serverProcessor);
      assertWithMessage("Expected " + clazz.getSimpleName()).fail();
    } catch (Throwable t) {
      // Expected
      assertThat(t).isInstanceOf(clazz);
      assertThat(t)
          .hasMessageThat()
          .isEqualTo("Not enough space in output buffer to encode UTF-8 string");
    }
  }

  private static byte[] encodeToByteArray(String message, int length, Utf8.Processor processor) {
    byte[] output = new byte[length];
    int unused = processor.encodeUtf8(message, output, 0, output.length);
    return output;
  }

  private static byte[] encodeToByteBuffer(
      String message, int length, boolean direct, Utf8.Processor processor) {
    ByteBuffer buffer = direct ? ByteBuffer.allocateDirect(length) : ByteBuffer.allocate(length);

    processor.encodeUtf8(message, buffer);
    buffer.flip();

    byte[] output = new byte[buffer.remaining()];
    buffer.get(output);
    return output;
  }

}
