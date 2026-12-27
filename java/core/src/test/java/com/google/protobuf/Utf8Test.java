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

  @Test
  public void testDecodeUtf8_asciiFastPath() throws Exception {
    assertDecodeAll("exact 0x00", "\u0000", new byte[] {0x00}, 0, 1);
    assertDecodeAll("exact 0x7F", "\u007F", new byte[] {0x7F}, 0, 1);
    assertDecodeAll("empty at end", "", new byte[] {'a', 'b', 'c'}, 3, 0);

    for (int len = 0; len <= 8; len++) {
      String expected = asciiOfLength(len);
      byte[] exact = expected.getBytes(StandardCharsets.US_ASCII);
      // Zero trailing padding catches over-reads past limit in the 4-byte unrolled loop.
      assertDecodeAll("exact len=" + len, expected, exact, 0, len);
      assertDecodeAll("guarded len=" + len, expected, guardedSlice(3, exact, (byte) 0xFF), 3, len);

      for (int pos = 0; pos < len; pos++) {
        byte[] buf = guardedSlice(3, exact, (byte) 0xFF);
        buf[3 + pos] = (byte) 0x80;
        String expectedLenient =
            expected.substring(0, pos) + '\uFFFD' + expected.substring(pos + 1);
        assertDecodeInvalid("len=" + len + ", pos=" + pos, expectedLenient, buf, 3, len);
      }
    }
  }

  @Test
  public void testDecodeUtf8_mixedAsciiAndMultibyte() throws Exception {
    // Exercise the 4-byte ASCII-run loop in decodeUtf8NonAscii before and after multibyte chars
    // (once resultPos and offset diverge), across every mod-4 run length and exact-fit bounds.
    for (String lead : new String[] {"\u00e9", "\u20ac", "\uD83D\uDE00"}) {
      for (int asciiLen = 0; asciiLen <= 9; asciiLen++) {
        String run = asciiOfLength(asciiLen);
        for (String tail : new String[] {"", "\u00e9"}) {
          String expected = "ABCD" + lead + run + tail;
          byte[] exact = expected.getBytes(StandardCharsets.UTF_8);
          String ctx = "leadLen=" + lead.length() + ", asciiLen=" + asciiLen + ", tail=" + tail;
          assertDecodeAll("exact " + ctx, expected, exact, 0, exact.length);
          assertDecodeAll(
              "guarded " + ctx, expected, guardedSlice(3, exact, (byte) 0xFF), 3, exact.length);
        }
        byte[] validPrefix = (lead + run).getBytes(StandardCharsets.UTF_8);
        byte[] withInvalid = Arrays.copyOf(validPrefix, validPrefix.length + 1);
        withInvalid[validPrefix.length] = (byte) 0x80;
        assertDecodeInvalid(
            "invalid after run asciiLen=" + asciiLen,
            lead + run + '\uFFFD',
            withInvalid,
            0,
            withInvalid.length);
      }
    }

    // Truncated 2-, 3-, and 4-byte tails with a valid continuation byte immediately past limit.
    byte[][] truncated = {
      {(byte) 0xFF, 'A', 'B', 'C', 'D', (byte) 0xC3, (byte) 0xA9},
      {(byte) 0xFF, 'A', 'B', 'C', 'D', (byte) 0xE2, (byte) 0x82, (byte) 0x80},
      {(byte) 0xFF, 'A', 'B', 'C', 'D', (byte) 0xF0, (byte) 0x9F, (byte) 0x98, (byte) 0x80},
    };
    for (byte[] buf : truncated) {
      int len = buf.length - 2;
      String expectedLenient = new String(buf, 1, len, StandardCharsets.UTF_8);
      assertDecodeInvalid("truncated len=" + len, expectedLenient, buf, 1, len);
    }
  }

  @Test
  public void testDecodeUtf8_invalidSliceBounds() throws Exception {
    // Non-ASCII byte at index 1 ensures overflow (1 + Integer.MAX_VALUE) would enter
    // decodeUtf8NonAscii if limit < 0 were not checked.
    byte[] bytes = new byte[] {'a', (byte) 0x80, 'c', 'd', 'e'};
    int[][] invalidSlices = {
      {-1, 0},
      {-1, 1},
      {0, -1},
      {5, -1},
      {1, Integer.MAX_VALUE},
      {Integer.MAX_VALUE, 1},
      {Integer.MAX_VALUE, Integer.MAX_VALUE},
      {3, 3},
      {5, 1},
      {6, 0},
      {0, 6},
    };
    for (int[] slice : invalidSlices) {
      int index = slice[0];
      int size = slice[1];
      String ctx = "index=" + index + ", size=" + size;
      assertThrows(
          ctx,
          IndexOutOfBoundsException.class,
          () -> mobileProcessor.decodeUtf8(bytes, index, size));
      assertThrows(
          ctx,
          IndexOutOfBoundsException.class,
          () -> Utf8.MobileProcessor.decodeUtf8LenientStatic(bytes, index, size));
      assertThrows(
          ctx, IndexOutOfBoundsException.class, () -> Utf8.decodeUtf8Lenient(bytes, index, size));
      if (size != 0) {
        assertThrows(
            ctx, IndexOutOfBoundsException.class, () -> Utf8.decodeUtf8(bytes, index, size));
      } else {
        assertWithMessage(ctx).that(Utf8.decodeUtf8(bytes, index, 0)).isEqualTo("");
      }
    }
  }

  private static String asciiOfLength(int len) {
    if (len == 0) {
      return "";
    }
    if (len == 1) {
      return "\u0000";
    }
    return "\u0000" + "abcdefgh".substring(0, len - 2) + "\u007F";
  }

  private static byte[] guardedSlice(int offset, byte[] payload, byte guard) {
    byte[] buf = new byte[offset + payload.length + 4];
    Arrays.fill(buf, guard);
    System.arraycopy(payload, 0, buf, offset, payload.length);
    return buf;
  }

  private static void assertDecodeAll(String ctx, String expected, byte[] buf, int offset, int len)
      throws InvalidProtocolBufferException {
    assertWithMessage(ctx).that(mobileProcessor.decodeUtf8(buf, offset, len)).isEqualTo(expected);
    assertWithMessage(ctx).that(Utf8.decodeUtf8(buf, offset, len)).isEqualTo(expected);
    assertWithMessage(ctx).that(Utf8.decodeUtf8Lenient(buf, offset, len)).isEqualTo(expected);
    assertWithMessage(ctx)
        .that(Utf8.MobileProcessor.decodeUtf8LenientStatic(buf, offset, len))
        .isEqualTo(expected);
  }

  private static void assertDecodeInvalid(
      String ctx, String expectedLenient, byte[] buf, int offset, int len) {
    String expectedMsg = InvalidProtocolBufferException.invalidUtf8().getMessage();
    assertWithMessage(ctx)
        .that(
            assertThrows(
                InvalidProtocolBufferException.class,
                () -> mobileProcessor.decodeUtf8(buf, offset, len)))
        .hasMessageThat()
        .isEqualTo(expectedMsg);
    assertWithMessage(ctx)
        .that(
            assertThrows(
                InvalidProtocolBufferException.class, () -> Utf8.decodeUtf8(buf, offset, len)))
        .hasMessageThat()
        .isEqualTo(expectedMsg);
    assertWithMessage(ctx)
        .that(Utf8.decodeUtf8Lenient(buf, offset, len))
        .isEqualTo(expectedLenient);
    assertWithMessage(ctx)
        .that(Utf8.MobileProcessor.decodeUtf8LenientStatic(buf, offset, len))
        .isEqualTo(expectedLenient);
  }
}
