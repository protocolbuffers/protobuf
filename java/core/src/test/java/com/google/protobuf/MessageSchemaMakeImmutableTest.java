// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static org.junit.Assert.assertThrows;

import com.google.protobuf.UnittestLite.TestAllExtensionsLite;
import com.google.protobuf.UnittestLite.TestAllTypesLite;
import com.google.protobuf.testing.Proto3TestingLite.Proto3MessageLite;
import com.google.protobuf.testing.Proto3TestingLite.Proto3MessageLiteWithMaps;
import java.io.IOException;
import java.util.List;
import java.util.Map;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/**
 * Unit tests for {@link MessageSchema#makeImmutable} covering bitmask traversal (< 63), overflow
 * traversal (>= 63), scalar-leaf messages, non-leaf recursion, oneof handling, extensions, maps,
 * and null-message safety.
 */
@RunWith(JUnit4.class)
public class MessageSchemaMakeImmutableTest {

  @Test
  public void makeImmutable_nullMessage_isNoOp() {
    Schema<TestAllTypesLite.NestedMessage> leafSchema =
        Protobuf.getInstance().schemaFor(TestAllTypesLite.NestedMessage.class);
    Schema<TestAllTypesLite> complexSchema =
        Protobuf.getInstance().schemaFor(TestAllTypesLite.class);

    leafSchema.makeImmutable(null);
    complexSchema.makeImmutable(null);
  }

  @Test
  public void makeImmutable_scalarLeaf_clearsMemoizedStateFreezesUnknownsAndIsIdempotent() {
    Schema<TestAllTypesLite.NestedMessage> schema =
        Protobuf.getInstance().schemaFor(TestAllTypesLite.NestedMessage.class);
    TestAllTypesLite.NestedMessage msg =
        TestAllTypesLite.NestedMessage.getDefaultInstance().newMutableInstance();
    msg.setMemoizedHashCode(12345);
    msg.setMemoizedSerializedSize(42);
    UnknownFieldSetLite unknowns = UnknownFieldSetLite.newInstance();
    unknowns.storeField(WireFormat.makeTag(999, WireFormat.WIRETYPE_VARINT), 7L);
    msg.unknownFields = unknowns;

    assertThat(msg.isMutable()).isTrue();
    schema.makeImmutable(msg);

    assertThat(msg.isMutable()).isFalse();
    assertThat(msg.getMemoizedHashCode()).isEqualTo(GeneratedMessageLite.UNINITIALIZED_HASH_CODE);
    assertThat(msg.getMemoizedSerializedSize())
        .isEqualTo(GeneratedMessageLite.UNINITIALIZED_SERIALIZED_SIZE);
    assertThrows(UnsupportedOperationException.class, unknowns::checkMutable);

    // Calling makeImmutable a second time must be a safe no-op.
    schema.makeImmutable(msg);
    assertThat(msg.isMutable()).isFalse();
  }

  @Test
  public void makeImmutable_nestedMessagesGroupsAndLists_freezesAllAndUnknowns() throws Exception {
    Schema<TestAllTypesLite> schema = Protobuf.getInstance().schemaFor(TestAllTypesLite.class);
    TestAllTypesLite source =
        TestAllTypesLite.newBuilder()
            .setOptionalNestedMessage(TestAllTypesLite.NestedMessage.newBuilder().setBb(7))
            .setOptionalGroup(TestAllTypesLite.OptionalGroup.newBuilder().setA(3))
            .addRepeatedString("a")
            .addRepeatedInt32(1)
            .build();
    TestAllTypesLite msg = mergeMutable(schema, source);

    assertThat(msg.isMutable()).isTrue();
    assertThat(msg.getRepeatedStringList().add("b")).isTrue();
    assertThat(msg.getRepeatedInt32List().add(2)).isTrue();

    schema.makeImmutable(msg);

    assertThat(msg.isMutable()).isFalse();
    assertThat(msg.getOptionalNestedMessage().isMutable()).isFalse();
    assertThat(msg.getOptionalGroup().isMutable()).isFalse();
    List<String> repeatedStringList = msg.getRepeatedStringList();
    List<Integer> repeatedInt32List = msg.getRepeatedInt32List();
    assertThrows(UnsupportedOperationException.class, () -> repeatedStringList.add("c"));
    assertThrows(UnsupportedOperationException.class, () -> repeatedInt32List.add(3));
  }

  @Test
  public void makeImmutable_nonLeafRecursiveChildren_freezesGrandchildren() throws Exception {
    Schema<Proto3MessageLite> schema = Protobuf.getInstance().schemaFor(Proto3MessageLite.class);
    Proto3MessageLite source =
        Proto3MessageLite.newBuilder()
            .setFieldMessage10(
                Proto3MessageLite.newBuilder()
                    .setFieldMessage10(Proto3MessageLite.newBuilder().setFieldInt325(42)))
            .build();
    Proto3MessageLite parent = mergeMutable(schema, source);

    schema.makeImmutable(parent);

    assertThat(isMutable(parent)).isFalse();
    assertThat(isMutable(parent.getFieldMessage10())).isFalse();
    assertThat(isMutable(parent.getFieldMessage10().getFieldMessage10())).isFalse();
  }

  @Test
  public void makeImmutable_mapsBelowAndAboveBitmaskBoundary_freezesMutableMaps() throws Exception {
    Schema<Proto3MessageLiteWithMaps> schema =
        Protobuf.getInstance().schemaFor(Proto3MessageLiteWithMaps.class);
    // Field 1 is at index 0 (< 63 bitmask) and field 204 is at index 203 (>= 63 overflow).
    Proto3MessageLiteWithMaps source =
        Proto3MessageLiteWithMaps.newBuilder()
            .putFieldMapBoolBool1(true, false)
            .putFieldMapUint64Uint64204(1L, 2L)
            .build();
    Proto3MessageLiteWithMaps msg = mergeMutable(schema, source);

    schema.makeImmutable(msg);

    assertThat(isMutable(msg)).isFalse();
    Map<Boolean, Boolean> map1 = msg.getFieldMapBoolBool1Map();
    Map<Long, Long> map204 = msg.getFieldMapUint64Uint64204Map();
    assertThrows(UnsupportedOperationException.class, () -> map1.put(false, true));
    assertThrows(UnsupportedOperationException.class, () -> map204.put(3L, 4L));
  }

  @Test
  public void makeImmutable_oneofActiveMessageScalarAndUnset_freezesCorrectly() throws Exception {
    Schema<Proto3MessageLite> schema = Protobuf.getInstance().schemaFor(Proto3MessageLite.class);

    // Active nested message in oneof (field_message_62).
    Proto3MessageLite withMessage =
        mergeMutable(
            schema,
            Proto3MessageLite.newBuilder()
                .setFieldMessage62(Proto3MessageLite.newBuilder().setFieldInt325(9))
                .build());
    schema.makeImmutable(withMessage);
    assertThat(isMutable(withMessage)).isFalse();
    assertThat(isMutable(withMessage.getFieldMessage62())).isFalse();

    // Active scalar string in oneof (field_string_61) — skips binary search and does not throw.
    Proto3MessageLite withScalar =
        mergeMutable(schema, Proto3MessageLite.newBuilder().setFieldString61("scalar").build());
    schema.makeImmutable(withScalar);
    assertThat(isMutable(withScalar)).isFalse();
    assertThat(withScalar.getFieldString61()).isEqualTo("scalar");

    // Unset oneof (case == 0).
    Proto3MessageLite unset = schema.newInstance();
    schema.makeImmutable(unset);
    assertThat(isMutable(unset)).isFalse();
  }

  @Test
  public void makeImmutable_mutableExtensions_freezesExtensionFieldSet() {
    Schema<TestAllExtensionsLite> schema =
        Protobuf.getInstance().schemaFor(TestAllExtensionsLite.class);
    TestAllExtensionsLite extMsg = TestAllExtensionsLite.getDefaultInstance().newMutableInstance();
    extMsg
        .ensureExtensionsAreMutable()
        .setField(UnittestLite.optionalInt32ExtensionLite.descriptor, 42);
    assertThat(extMsg.extensions.isImmutable()).isFalse();

    schema.makeImmutable(extMsg);

    assertThat(extMsg.isMutable()).isFalse();
    assertThat(extMsg.extensions.isImmutable()).isTrue();
    assertThat(extMsg.getExtension(UnittestLite.optionalInt32ExtensionLite)).isEqualTo(42);
  }

  private static boolean isMutable(GeneratedMessageLite<?, ?> msg) {
    return msg.isMutable();
  }

  /** Parses {@code source}'s wire bytes into a fresh mutable instance without freezing it. */
  private static <T extends GeneratedMessageLite<T, ?>> T mergeMutable(Schema<T> schema, T source)
      throws IOException {
    byte[] bytes = source.toByteArray();
    T msg = schema.newInstance();
    schema.mergeFrom(msg, bytes, 0, bytes.length, new ArrayDecoders.Registers());
    return msg;
  }
}
