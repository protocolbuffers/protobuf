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
  public void testDecodePackedBoolList_2gb_beyondEndOfArray() {
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedBoolList(
                packedSizeBytesNoTag(2_000_000_000), 0, new BooleanArrayList(), registers));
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
  public void testDecodePackedBoolAndFixedLists_nonCanonicalMultiChunkAndUnaligned()
      throws Exception {
    // Truncated trailing varint overrunning fieldLimit in decodePackedBoolList.
    byte[] truncatedBool = new byte[] {2, 0x01, (byte) 0x80, 0x01};
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedBoolList(
                truncatedBool, 0, new BooleanArrayList(), registers));

    // Non-canonical multi-byte bools: 0x81 0x00 (true), 0x80 0x00 (false), 0x01 (true), 0x00.
    BooleanArrayList bools = new BooleanArrayList();
    byte[] boolChunk1 = new byte[] {4, (byte) 0x81, 0x00, (byte) 0x80, 0x00};
    byte[] boolChunk2 = new byte[] {2, 0x01, 0x00};
    assertThat(ArrayDecoders.decodePackedBoolList(boolChunk1, 0, bools, registers))
        .isEqualTo(boolChunk1.length);
    assertThat(ArrayDecoders.decodePackedBoolList(boolChunk2, 0, bools, registers))
        .isEqualTo(boolChunk2.length);
    assertThat(bools).containsExactly(true, false, true, false).inOrder();

    // Non-multiple-of-4/8 packed fixed-width chunks still throw after exact initial pre-sizing.
    byte[] unalignedFixed32 = new byte[] {5, 1, 2, 3, 4, 5, 6, 7, 8};
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFixed32List(
                unalignedFixed32, 0, new IntArrayList(), registers));
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFloatList(
                unalignedFixed32, 0, new FloatArrayList(), registers));
    byte[] unalignedFixed64 = new byte[] {9, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedFixed64List(
                unalignedFixed64, 0, new LongArrayList(), registers));
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            ArrayDecoders.decodePackedDoubleList(
                unalignedFixed64, 0, new DoubleArrayList(), registers));
  }

  @Test
  public void testSaturatedAdd() {
    assertThat(ArrayDecoders.saturatedAdd(0, 0)).isEqualTo(0);
    assertThat(ArrayDecoders.saturatedAdd(100, 200)).isEqualTo(300);
    assertThat(ArrayDecoders.saturatedAdd(Integer.MAX_VALUE - 1, 1)).isEqualTo(Integer.MAX_VALUE);
    assertThat(ArrayDecoders.saturatedAdd(Integer.MAX_VALUE, 1)).isEqualTo(Integer.MAX_VALUE);
    assertThat(ArrayDecoders.saturatedAdd(1_500_000_000, 1_000_000_000))
        .isEqualTo(Integer.MAX_VALUE);
    assertThat(ArrayDecoders.saturatedAdd(Integer.MAX_VALUE, Integer.MAX_VALUE))
        .isEqualTo(Integer.MAX_VALUE);
  }

  @Test
  public void testDecodePackedBoolAndFixedLists_immutableEmptyListThrowsWithoutMutatingSingleton() {
    byte[] nonEmptyBool = new byte[] {1, 0x01};
    byte[] nonEmptyFixed32 = new byte[] {4, 1, 0, 0, 0};
    byte[] nonEmptyFixed64 = new byte[] {8, 1, 0, 0, 0, 0, 0, 0, 0};
    BooleanArrayList emptyBools = BooleanArrayList.emptyList();
    IntArrayList emptyInts = IntArrayList.emptyList();
    LongArrayList emptyLongs = LongArrayList.emptyList();
    FloatArrayList emptyFloats = FloatArrayList.emptyList();
    DoubleArrayList emptyDoubles = DoubleArrayList.emptyList();

    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedBoolList(nonEmptyBool, 0, emptyBools, registers));
    assertThrows(UnsupportedOperationException.class, () -> emptyBools.ensureCapacity(1));

    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedFixed32List(nonEmptyFixed32, 0, emptyInts, registers));
    assertThrows(UnsupportedOperationException.class, () -> emptyInts.ensureCapacity(1));

    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedFixed64List(nonEmptyFixed64, 0, emptyLongs, registers));
    assertThrows(UnsupportedOperationException.class, () -> emptyLongs.ensureCapacity(1));

    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedFloatList(nonEmptyFixed32, 0, emptyFloats, registers));
    assertThrows(UnsupportedOperationException.class, () -> emptyFloats.ensureCapacity(1));

    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedDoubleList(nonEmptyFixed64, 0, emptyDoubles, registers));
    assertThrows(UnsupportedOperationException.class, () -> emptyDoubles.ensureCapacity(1));
  }

  @Test
  public void testDecodePackedBoolAndFixedLists_emptyAndVariousSizesWithAppend() throws Exception {
    // Empty packed payload leaves mutable lists empty without throwing, while immutable singletons
    // reject ensureCapacity via ensureIsMutable().
    byte[] emptyPacked = new byte[] {0};
    BooleanArrayList emptyMutableBools = new BooleanArrayList();
    IntArrayList emptyMutableInts = new IntArrayList();
    LongArrayList emptyMutableLongs = new LongArrayList();
    FloatArrayList emptyMutableFloats = new FloatArrayList();
    DoubleArrayList emptyMutableDoubles = new DoubleArrayList();
    assertThat(ArrayDecoders.decodePackedBoolList(emptyPacked, 0, emptyMutableBools, registers))
        .isEqualTo(1);
    assertThat(ArrayDecoders.decodePackedFixed32List(emptyPacked, 0, emptyMutableInts, registers))
        .isEqualTo(1);
    assertThat(ArrayDecoders.decodePackedFixed64List(emptyPacked, 0, emptyMutableLongs, registers))
        .isEqualTo(1);
    assertThat(ArrayDecoders.decodePackedFloatList(emptyPacked, 0, emptyMutableFloats, registers))
        .isEqualTo(1);
    assertThat(ArrayDecoders.decodePackedDoubleList(emptyPacked, 0, emptyMutableDoubles, registers))
        .isEqualTo(1);
    assertThat(emptyMutableBools).isEmpty();
    assertThat(emptyMutableInts).isEmpty();
    assertThat(emptyMutableLongs).isEmpty();
    assertThat(emptyMutableFloats).isEmpty();
    assertThat(emptyMutableDoubles).isEmpty();
    BooleanArrayList emptyImmutableBools = BooleanArrayList.emptyList();
    IntArrayList emptyImmutableInts = IntArrayList.emptyList();
    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedBoolList(emptyPacked, 0, emptyImmutableBools, registers));
    assertThrows(
        UnsupportedOperationException.class,
        () -> ArrayDecoders.decodePackedFixed32List(emptyPacked, 0, emptyImmutableInts, registers));

    // Small-to-medium packed sizes (0, 1, 2, 4, 10, 100) followed by appending a 2nd chunk and
    // add*().
    int[] sizes = {0, 1, 2, 4, 10, 100};
    for (int n : sizes) {
      byte[] boolChunk = withPadding(encodePackedBool(n), 2, 3);
      BooleanArrayList bools = new BooleanArrayList();
      assertThat(ArrayDecoders.decodePackedBoolList(boolChunk, 2, bools, registers))
          .isEqualTo(boolChunk.length - 3);
      assertThat(bools).hasSize(n);
      assertThat(ArrayDecoders.decodePackedBoolList(boolChunk, 2, bools, registers))
          .isEqualTo(boolChunk.length - 3);
      bools.addBoolean(true);
      assertThat(bools).hasSize(2 * n + 1);
      for (int i = 0; i < n; i++) {
        assertThat(bools.getBoolean(i)).isEqualTo((i & 1) == 0);
        assertThat(bools.getBoolean(n + i)).isEqualTo((i & 1) == 0);
      }
      assertThat(bools.getBoolean(2 * n)).isTrue();

      byte[] fixed32Chunk = encodePackedFixed32(n);
      IntArrayList ints = new IntArrayList();
      assertThat(ArrayDecoders.decodePackedFixed32List(fixed32Chunk, 0, ints, registers))
          .isEqualTo(fixed32Chunk.length);
      assertThat(ints).hasSize(n);
      assertThat(ArrayDecoders.decodePackedFixed32List(fixed32Chunk, 0, ints, registers))
          .isEqualTo(fixed32Chunk.length);
      ints.addInt(999);
      assertThat(ints).hasSize(2 * n + 1);
      for (int i = 0; i < n; i++) {
        assertThat(ints.getInt(i)).isEqualTo(i);
        assertThat(ints.getInt(n + i)).isEqualTo(i);
      }
      assertThat(ints.getInt(2 * n)).isEqualTo(999);

      byte[] fixed64Chunk = encodePackedFixed64(n);
      LongArrayList longs = new LongArrayList();
      assertThat(ArrayDecoders.decodePackedFixed64List(fixed64Chunk, 0, longs, registers))
          .isEqualTo(fixed64Chunk.length);
      assertThat(longs).hasSize(n);
      assertThat(ArrayDecoders.decodePackedFixed64List(fixed64Chunk, 0, longs, registers))
          .isEqualTo(fixed64Chunk.length);
      longs.addLong(999L);
      assertThat(longs).hasSize(2 * n + 1);
      for (int i = 0; i < n; i++) {
        assertThat(longs.getLong(i)).isEqualTo(i);
        assertThat(longs.getLong(n + i)).isEqualTo(i);
      }
      assertThat(longs.getLong(2 * n)).isEqualTo(999L);

      byte[] floatChunk = encodePackedFloat(n);
      FloatArrayList floats = new FloatArrayList();
      assertThat(ArrayDecoders.decodePackedFloatList(floatChunk, 0, floats, registers))
          .isEqualTo(floatChunk.length);
      assertThat(floats).hasSize(n);
      assertThat(ArrayDecoders.decodePackedFloatList(floatChunk, 0, floats, registers))
          .isEqualTo(floatChunk.length);
      floats.addFloat(999.5f);
      assertThat(floats).hasSize(2 * n + 1);
      for (int i = 0; i < n; i++) {
        assertThat(floats.getFloat(i)).isEqualTo(i + 0.5f);
        assertThat(floats.getFloat(n + i)).isEqualTo(i + 0.5f);
      }
      assertThat(floats.getFloat(2 * n)).isEqualTo(999.5f);

      byte[] doubleChunk = encodePackedDouble(n);
      DoubleArrayList doubles = new DoubleArrayList();
      assertThat(ArrayDecoders.decodePackedDoubleList(doubleChunk, 0, doubles, registers))
          .isEqualTo(doubleChunk.length);
      assertThat(doubles).hasSize(n);
      assertThat(ArrayDecoders.decodePackedDoubleList(doubleChunk, 0, doubles, registers))
          .isEqualTo(doubleChunk.length);
      doubles.addDouble(999.5);
      assertThat(doubles).hasSize(2 * n + 1);
      for (int i = 0; i < n; i++) {
        assertThat(doubles.getDouble(i)).isEqualTo(i + 0.5);
        assertThat(doubles.getDouble(n + i)).isEqualTo(i + 0.5);
      }
      assertThat(doubles.getDouble(2 * n)).isEqualTo(999.5);
    }
  }

  private static byte[] encodePackedBool(int count) throws IOException {
    ByteString.Output payload = ByteString.newOutput();
    CodedOutputStream payloadOut = CodedOutputStream.newInstance(payload);
    for (int i = 0; i < count; i++) {
      payloadOut.writeBoolNoTag((i & 1) == 0);
    }
    payloadOut.flush();
    return framePackedPayload(payload.toByteString().toByteArray());
  }

  private static byte[] encodePackedFixed32(int count) throws IOException {
    ByteString.Output framed = ByteString.newOutput();
    CodedOutputStream framedOut = CodedOutputStream.newInstance(framed);
    framedOut.writeUInt32NoTag(count * 4);
    for (int i = 0; i < count; i++) {
      framedOut.writeFixed32NoTag(i);
    }
    framedOut.flush();
    return framed.toByteString().toByteArray();
  }

  private static byte[] encodePackedFixed64(int count) throws IOException {
    ByteString.Output framed = ByteString.newOutput();
    CodedOutputStream framedOut = CodedOutputStream.newInstance(framed);
    framedOut.writeUInt32NoTag(count * 8);
    for (int i = 0; i < count; i++) {
      framedOut.writeFixed64NoTag(i);
    }
    framedOut.flush();
    return framed.toByteString().toByteArray();
  }

  private static byte[] encodePackedFloat(int count) throws IOException {
    ByteString.Output framed = ByteString.newOutput();
    CodedOutputStream framedOut = CodedOutputStream.newInstance(framed);
    framedOut.writeUInt32NoTag(count * 4);
    for (int i = 0; i < count; i++) {
      framedOut.writeFloatNoTag(i + 0.5f);
    }
    framedOut.flush();
    return framed.toByteString().toByteArray();
  }

  private static byte[] encodePackedDouble(int count) throws IOException {
    ByteString.Output framed = ByteString.newOutput();
    CodedOutputStream framedOut = CodedOutputStream.newInstance(framed);
    framedOut.writeUInt32NoTag(count * 8);
    for (int i = 0; i < count; i++) {
      framedOut.writeDoubleNoTag(i + 0.5);
    }
    framedOut.flush();
    return framed.toByteString().toByteArray();
  }

  private static byte[] framePackedPayload(byte[] payloadBytes) throws IOException {
    ByteString.Output framed = ByteString.newOutput();
    CodedOutputStream framedOut = CodedOutputStream.newInstance(framed);
    framedOut.writeUInt32NoTag(payloadBytes.length);
    framedOut.writeRawBytes(payloadBytes);
    framedOut.flush();
    return framed.toByteString().toByteArray();
  }

  private static byte[] withPadding(byte[] chunk, int prefixBytes, int suffixBytes) {
    byte[] padded = new byte[prefixBytes + chunk.length + suffixBytes];
    for (int i = 0; i < prefixBytes; i++) {
      padded[i] = (byte) 0xAA;
    }
    System.arraycopy(chunk, 0, padded, prefixBytes, chunk.length);
    for (int i = 0; i < suffixBytes; i++) {
      padded[prefixBytes + chunk.length + i] = (byte) 0x55;
    }
    return padded;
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
