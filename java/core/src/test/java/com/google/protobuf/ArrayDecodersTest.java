// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static org.junit.Assert.assertThrows;

import com.google.protobuf.ArrayDecoders.Registers;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

@RunWith(JUnit4.class)
public class ArrayDecodersTest {

  private static final int TAG = WireFormat.makeTag(1, WireFormat.WIRETYPE_LENGTH_DELIMITED);
  private static final ByteString NEGATIVE_SIZE_0 = generateNegativeLength(0);
  private static final ByteString NEGATIVE_SIZE_1 = generateNegativeLength(1);

  private Registers registers;

  @Before
  public void setUp() {
    registers = new Registers();
    registers.int1 = TAG;
  }

  @Test
  public void testException_decodeString() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.decodeString(NEGATIVE_SIZE_0.toByteArray(), 0, registers));
  }

  @Test
  public void testException_decodeStringRequireUtf8() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.decodeStringRequireUtf8(NEGATIVE_SIZE_0.toByteArray(), 0, registers));
  }

  @Test
  public void testException_decodeBytes() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.decodeBytes(NEGATIVE_SIZE_0.toByteArray(), 0, registers));
  }

  @Test
  public void testException_decodeStringList_first() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringList(
                TAG,
                NEGATIVE_SIZE_0.toByteArray(),
                0,
                NEGATIVE_SIZE_0.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeStringList_second() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringList(
                TAG,
                NEGATIVE_SIZE_1.toByteArray(),
                0,
                NEGATIVE_SIZE_1.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeStringListRequireUtf8_first() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringListRequireUtf8(
                TAG,
                NEGATIVE_SIZE_0.toByteArray(),
                0,
                NEGATIVE_SIZE_0.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeStringListRequireUtf8_second() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringListRequireUtf8(
                TAG,
                NEGATIVE_SIZE_1.toByteArray(),
                0,
                NEGATIVE_SIZE_1.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeBytesList_first() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeBytesList(
                TAG,
                NEGATIVE_SIZE_0.toByteArray(),
                0,
                NEGATIVE_SIZE_0.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeBytesList_second() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeBytesList(
                TAG,
                NEGATIVE_SIZE_1.toByteArray(),
                0,
                NEGATIVE_SIZE_1.size(),
                new ProtobufArrayList<Object>(),
                registers));
  }

  @Test
  public void testException_decodeUnknownField() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeUnknownField(
                TAG,
                NEGATIVE_SIZE_0.toByteArray(),
                0,
                NEGATIVE_SIZE_0.size(),
                UnknownFieldSetLite.newInstance(),
                registers));
  }

  @Test
  public void testDecodePackedFixed32List_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedFixed32List(
                    packedSizeBytesNoTag(-1), 0, new IntArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedFixed32List_overflowsArrayEnd() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedFixed32List(
                    packedSizeBytesNoTag(Integer.MAX_VALUE - 5), 0, new IntArrayList(), registers));
    assertThat(e).hasMessageThat().contains("truncated");
  }

  @Test
  public void testDecodePackedFixed32List_2gb_beyondEndOfArray() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFixed32List(
                packedSizeBytesNoTag(2_000_000_000), 0, new IntArrayList(), registers));
  }

  @Test
  public void testDecodePackedFixed64List_2gb_beyondEndOfArray() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFixed64List(
                packedSizeBytesNoTag(2_000_000_000), 0, new LongArrayList(), registers));
  }

  @Test
  public void testDecodePackedFloatList_2gb_beyondEndOfArray() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFloatList(
                packedSizeBytesNoTag(2_000_000_000), 0, new FloatArrayList(), registers));
  }

  @Test
  public void testDecodePackedDoubleList_2gb_beyondEndOfArray() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedDoubleList(
                packedSizeBytesNoTag(2_000_000_000), 0, new DoubleArrayList(), registers));
  }

  @Test
  public void testDecodePackedFixed64List_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedFixed64List(
                    packedSizeBytesNoTag(-1), 0, new LongArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedFloatList_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedFloatList(
                    packedSizeBytesNoTag(-1), 0, new FloatArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedDoubleList_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedDoubleList(
                    packedSizeBytesNoTag(-1), 0, new DoubleArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedBoolList_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedBoolList(
                    packedSizeBytesNoTag(-1), 0, new BooleanArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedSInt32List_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedSInt32List(
                    packedSizeBytesNoTag(-1), 0, new IntArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testDecodePackedSInt64List_negativeSize() {
    InvalidProtocolBufferException e =
        assertThrows(
            InvalidProtocolBufferException.class,
            () ->
                ArrayDecoders.decodePackedSInt64List(
                    packedSizeBytesNoTag(-1), 0, new LongArrayList(), registers));
    assertThat(e).hasMessageThat().contains("negative size");
  }

  @Test
  public void testException_decodeHugeField() {
    byte[] badBytes =
        new byte[] {
          (byte) 0x80, (byte) 0xFF, (byte) 0xFF, (byte) 0xEF, 0x73, 0x74, 0x69, 0x6E, 0x67
        };
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeUnknownField(
                TAG, badBytes, 0, badBytes.length, UnknownFieldSetLite.newInstance(), registers));

    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.decodeBytes(badBytes, 0, registers));

    byte[] badBytesList =
        new byte[] {
          0x01,
          0x77,
          0x0A,
          (byte) 0x80,
          (byte) 0xFF,
          (byte) 0xFF,
          (byte) 0xEF,
          0x73,
          0x74,
          0x69,
          0x6E,
          0x67
        };
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeBytesList(
                TAG, badBytesList, 0, badBytes.length, new ProtobufArrayList<>(), registers));
  }

  @Test
  public void testException_decodeString_truncated() {
    byte[] data = packedSizeBytesNoTag(Integer.MAX_VALUE);
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testException_decodeStringRequireUtf8_truncated() {
    byte[] data = packedSizeBytesNoTag(Integer.MAX_VALUE);
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.decodeStringRequireUtf8(data, 0, registers));
  }

  @Test
  public void testException_decodeStringList_truncated() {
    byte[] data = packedSizeBytesNoTag(Integer.MAX_VALUE);
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringList(
                TAG, data, 0, data.length, new ProtobufArrayList<Object>(), registers));
  }

  @Test
  public void testException_decodeStringListRequireUtf8_truncated() {
    byte[] data = packedSizeBytesNoTag(Integer.MAX_VALUE);
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodeStringListRequireUtf8(
                TAG, data, 0, data.length, new ProtobufArrayList<Object>(), registers));
  }

  @Test
  public void testException_skipField_negativeSize_standard() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.skipField(
                TAG,
                NEGATIVE_SIZE_0.toByteArray(),
                0,
                NEGATIVE_SIZE_0.size(),
                registers));
  }

  @Test
  public void testException_skipField_negativeSize_crafted() {
    // -6 encoded as 5-byte varint
    byte[] data = new byte[] {(byte) 0xFA, (byte) 0xFF, (byte) 0xFF, (byte) 0xFF, (byte) 0x0F};
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.skipField(TAG, data, 0, data.length, registers));
  }

  @Test(timeout = 1000)
  public void testException_skipField_infiniteLoop() {
    // Payload that triggers the infinite loop:
    // Byte 0: 0x0B (Start Group 1)
    // Byte 1: 0x12 (Length Delimited 2)
    // Byte 2-6: FA FF FF FF 0F (Length -6)
    byte[] data =
        new byte[] {0x0B, 0x12, (byte) 0xFA, (byte) 0xFF, (byte) 0xFF, (byte) 0xFF, (byte) 0x0F};
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> ArrayDecoders.skipField(0x0B, data, 1, data.length, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_rejectsFiveByteOverflow() {
    byte[] data =
        new byte[] {(byte) 0x83, (byte) 0x80, (byte) 0x80, (byte) 0x80, 0x10, 'a', 'b', 'c'};
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_rejectsFiveByteNegative() {
    byte[] data =
        new byte[] {(byte) 0x80, (byte) 0x80, (byte) 0x80, (byte) 0x80, 0x08, 'a', 'b', 'c'};
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_rejectsSixByteOverflowAndOverlong() {
    byte[] data =
        new byte[] {
          (byte) 0x83, (byte) 0x80, (byte) 0x80, (byte) 0x80, (byte) 0x80, 0x01, 'a', 'b', 'c'
        };
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_rejectsSixByteOverlong() {
    byte[] data =
        new byte[] {
          (byte) 0x83, (byte) 0x80, (byte) 0x80, (byte) 0x80, (byte) 0x80, 0x00, 'a', 'b', 'c'
        };
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_rejectsElevenByteOverlong() {
    byte[] data =
        new byte[] {
          (byte) 0x83,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          (byte) 0x80,
          0x01,
          'a',
          'b',
          'c'
        };
    assertThrows(
        InvalidProtocolBufferException.class, () -> ArrayDecoders.decodeString(data, 0, registers));
  }

  @Test
  public void testDecodeLengthPrefixVarint_truncatedAtLimit() {
    byte[] data = new byte[] {(byte) 0x83, (byte) 0x80, (byte) 0x80, (byte) 0x80, 0x10};
    InvalidProtocolBufferException truncated =
        assertThrows(
            InvalidProtocolBufferException.class,
            () -> ArrayDecoders.decodeLengthPrefixVarint(data, 0, 3, registers));
    assertThat(truncated)
        .hasMessageThat()
        .isEqualTo(InvalidProtocolBufferException.truncatedMessage().getMessage());
  }

  @Test
  public void testDecodeString() throws Exception {
    byte[] buf =
        encodeLengthPrefixed(
            false,
            bytes("hello"),
            bytes(""),
            bytes("caf\u00e9"),
            new byte[] {'a', 'b', (byte) 0x80, 'z'});
    int pos = ArrayDecoders.decodeString(buf, 1, registers);
    assertThat(registers.object1).isEqualTo("hello");
    pos = ArrayDecoders.decodeString(buf, pos, registers);
    assertThat(registers.object1).isEqualTo("");
    pos = ArrayDecoders.decodeString(buf, pos, registers);
    assertThat(registers.object1).isEqualTo("caf\u00e9");
    pos = ArrayDecoders.decodeString(buf, pos, registers);
    assertThat(registers.object1).isEqualTo("ab\uFFFDz");
    assertThat(pos).isEqualTo(buf.length);
  }

  @Test
  public void testDecodeStringList() throws Exception {
    byte[] buf =
        encodeLengthPrefixed(
            true,
            new byte[] {'a', (byte) 0x80, 'b'},
            bytes(""),
            bytes("test"),
            new byte[] {'x', (byte) 0x80, 'y'});
    ProtobufArrayList<String> list = new ProtobufArrayList<>();
    assertThat(ArrayDecoders.decodeStringList(TAG, buf, 1, buf.length, list, registers))
        .isEqualTo(buf.length);
    assertThat(list).containsExactly("a\uFFFDb", "", "test", "x\uFFFDy").inOrder();
  }

  @Test
  public void testDecodeStringListRequireUtf8() throws Exception {
    byte[] valid = encodeLengthPrefixed(true, bytes("test"), bytes(""), bytes("caf\u00e9"));
    ProtobufArrayList<String> list = new ProtobufArrayList<>();
    assertThat(
            ArrayDecoders.decodeStringListRequireUtf8(TAG, valid, 1, valid.length, list, registers))
        .isEqualTo(valid.length);
    assertThat(list).containsExactly("test", "", "caf\u00e9").inOrder();

    String invalidUtf8Msg = InvalidProtocolBufferException.invalidUtf8().getMessage();
    byte[] invalidFirst =
        encodeLengthPrefixed(true, new byte[] {'a', (byte) 0x80, 'b'}, bytes("test"));
    byte[] invalidLater =
        encodeLengthPrefixed(true, bytes("test"), bytes(""), new byte[] {'a', (byte) 0x80, 'b'});
    for (byte[] buf : new byte[][] {invalidFirst, invalidLater}) {
      ProtobufArrayList<String> target = new ProtobufArrayList<>();
      InvalidProtocolBufferException thrown =
          assertThrows(
              InvalidProtocolBufferException.class,
              () ->
                  ArrayDecoders.decodeStringListRequireUtf8(
                      TAG, buf, 1, buf.length, target, registers));
      assertThat(thrown).hasMessageThat().isEqualTo(invalidUtf8Msg);
    }
  }

  private static byte[] bytes(String s) {
    return s.getBytes(StandardCharsets.UTF_8);
  }

  // Prepends a 0xFF guard byte at index 0 so callers decode from non-zero position 1.
  private static byte[] encodeLengthPrefixed(boolean withRepeatedTags, byte[]... items)
      throws Exception {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream coded = CodedOutputStream.newInstance(out);
    coded.writeRawByte((byte) 0xFF);
    for (int i = 0; i < items.length; i++) {
      if (withRepeatedTags && i > 0) {
        coded.writeUInt32NoTag(TAG);
      }
      coded.writeByteArrayNoTag(items[i]);
    }
    coded.flush();
    return out.toByteString().toByteArray();
  }

  // Encodes a single varint without a tag prefix.
  // For use when testing decoding of packed primitive lists.
  // e.g. size = -1 is not a proper byte size for a list.
  private static byte[] packedSizeBytesNoTag(int size) {
    try {
      ByteString.Output byteStringOutput = ByteString.newOutput();
      CodedOutputStream codedOutput = CodedOutputStream.newInstance(byteStringOutput);
      codedOutput.writeInt32NoTag(size);
      codedOutput.flush();
      return byteStringOutput.toByteString().toByteArray();
    } catch (IOException e) {
      throw new RuntimeException(e);
    }
  }

  private static ByteString generateNegativeLength(int count) {
    try {
      ByteString.Output byteStringOutput = ByteString.newOutput();
      CodedOutputStream codedOutput = CodedOutputStream.newInstance(byteStringOutput);

      // Write out count - 1 valid 0 length fields; we only write out tags after the field since
      // ArrayDecoders expects the first tag to already have been parsed.
      for (int i = 0; i < count; i++) {
        codedOutput.writeInt32NoTag(0);
        codedOutput.writeInt32NoTag(TAG);
      }

      // Write out a negative length
      codedOutput.writeInt32NoTag(-1);

      codedOutput.flush();

      return byteStringOutput.toByteString();
    } catch (IOException e) {
      throw new RuntimeException(e);
    }
  }
}
