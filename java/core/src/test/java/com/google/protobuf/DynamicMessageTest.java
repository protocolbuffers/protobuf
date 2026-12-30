// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static org.junit.Assert.assertThrows;

import com.google.protobuf.Descriptors.EnumDescriptor;
import com.google.protobuf.Descriptors.FieldDescriptor;
import com.google.protobuf.Descriptors.OneofDescriptor;
import com.google.protobuf.test.UnittestImport.ImportMessage;
import com.google.protobuf.testing.proto.TestProto3Optional;
import dynamicmessagetest.DynamicMessageTestProto.EmptyMessage;
import dynamicmessagetest.DynamicMessageTestProto.MessageWithMapFields;
import map_test.MapTestProto.TestMap;
import proto2_unittest.UnittestMset.TestMessageSetExtension2;
import proto2_unittest.UnittestProto;
import proto2_unittest.UnittestProto.TestAllExtensions;
import proto2_unittest.UnittestProto.TestAllTypes;
import proto2_unittest.UnittestProto.TestAllTypes.NestedMessage;
import proto2_unittest.UnittestProto.TestEmptyMessage;
import proto2_unittest.UnittestProto.TestFieldOrderings;
import proto2_unittest.UnittestProto.TestOneof2;
import proto2_unittest.UnittestProto.TestPackedTypes;
import proto2_unittest.UnittestProto.TestRequiredForeign;
import proto2_wireformat_unittest.UnittestMsetWireFormat.TestMessageSet;
import proto3_unittest.UnittestProto3;
import java.io.IOException;
import java.util.ArrayList;
import org.junit.Test;
import org.junit.function.ThrowingRunnable;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/**
 * Unit test for {@link DynamicMessage}. See also {@link MessageTest}, which tests some {@link
 * DynamicMessage} functionality.
 */
@RunWith(JUnit4.class)
public class DynamicMessageTest {
  TestUtil.ReflectionTester reflectionTester =
      new TestUtil.ReflectionTester(TestAllTypes.getDescriptor(), null);

  TestUtil.ReflectionTester extensionsReflectionTester =
      new TestUtil.ReflectionTester(
          TestAllExtensions.getDescriptor(), TestUtil.getFullExtensionRegistry());
  TestUtil.ReflectionTester packedReflectionTester =
      new TestUtil.ReflectionTester(TestPackedTypes.getDescriptor(), null);

  @Test
  public void testDynamicMessageAccessors() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setAllFieldsViaReflection(builder);
    Message message = builder.build();
    reflectionTester.assertAllFieldsSetViaReflection(message);
  }

  @Test
  public void testSettersAfterBuild() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    Message firstMessage = builder.build();
    // double build()
    Message unused = builder.build();
    // clear() after build()
    builder.clear();
    // setters after build()
    reflectionTester.setAllFieldsViaReflection(builder);
    Message message = builder.build();
    reflectionTester.assertAllFieldsSetViaReflection(message);
    // repeated setters after build()
    reflectionTester.modifyRepeatedFieldsViaReflection(builder);
    message = builder.build();
    reflectionTester.assertRepeatedFieldsModifiedViaReflection(message);
    // firstMessage shouldn't have been modified.
    reflectionTester.assertClearViaReflection(firstMessage);
  }

  @Test
  public void testUnknownFields() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestEmptyMessage.getDescriptor());
    builder.setUnknownFields(
        UnknownFieldSet.newBuilder()
            .addField(1, UnknownFieldSet.Field.newBuilder().addVarint(1).build())
            .addField(2, UnknownFieldSet.Field.newBuilder().addFixed32(1).build())
            .build());
    Message message = builder.build();
    assertThat(builder.getUnknownFields().asMap()).hasSize(2);
    // clone() with unknown fields
    Message.Builder newBuilder = builder.clone();
    assertThat(newBuilder.getUnknownFields().asMap()).hasSize(2);
    // clear() with unknown fields
    newBuilder.clear();
    assertThat(newBuilder.getUnknownFields().asMap()).isEmpty();
    // serialize/parse with unknown fields
    newBuilder.mergeFrom(message.toByteString());
    assertThat(newBuilder.getUnknownFields().asMap()).hasSize(2);
  }

  @Test
  public void testDynamicMessageSettersRejectNull() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.assertReflectionSettersRejectNull(builder);
  }

  @Test
  public void testDynamicMessageExtensionAccessors() throws Exception {
    // We don't need to extensively test DynamicMessage's handling of
    // extensions because, frankly, it doesn't do anything special with them.
    // It treats them just like any other fields.
    Message.Builder builder = DynamicMessage.newBuilder(TestAllExtensions.getDescriptor());
    extensionsReflectionTester.setAllFieldsViaReflection(builder);
    Message message = builder.build();
    extensionsReflectionTester.assertAllFieldsSetViaReflection(message);
  }

  @Test
  public void testDynamicMessageExtensionSettersRejectNull() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllExtensions.getDescriptor());
    extensionsReflectionTester.assertReflectionSettersRejectNull(builder);
  }

  @Test
  public void testDynamicMessageRepeatedSetters() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setAllFieldsViaReflection(builder);
    reflectionTester.modifyRepeatedFieldsViaReflection(builder);
    Message message = builder.build();
    reflectionTester.assertRepeatedFieldsModifiedViaReflection(message);
  }

  @Test
  public void testDynamicMessageRepeatedSettersWithEmptyList() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setRepeatedFieldsToEmptyListViaReflection(builder);
    Message message = builder.build();
    reflectionTester.assertClearViaReflection(message);
    assertThat(message).isEqualTo(DynamicMessage.getDefaultInstance(TestAllTypes.getDescriptor()));
  }

  @Test
  public void testDynamicMessageRepeatedSettersRejectNull() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.assertReflectionRepeatedSettersRejectNull(builder);
  }

  @Test
  public void testDynamicMessageDefaults() throws Exception {
    reflectionTester.assertClearViaReflection(
        DynamicMessage.getDefaultInstance(TestAllTypes.getDescriptor()));
    reflectionTester.assertClearViaReflection(
        DynamicMessage.newBuilder(TestAllTypes.getDescriptor()).build());
  }

  @Test
  public void testDynamicMessageSerializedSize() throws Exception {
    TestAllTypes message = TestUtil.getAllSet();

    Message.Builder dynamicBuilder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setAllFieldsViaReflection(dynamicBuilder);
    Message dynamicMessage = dynamicBuilder.build();

    assertThat(message.getSerializedSize()).isEqualTo(dynamicMessage.getSerializedSize());
  }

  @Test
  public void testDynamicMessageSerialization() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setAllFieldsViaReflection(builder);
    Message message = builder.build();

    ByteString rawBytes = message.toByteString();
    TestAllTypes message2 = TestAllTypes.parseFrom(rawBytes);

    TestUtil.assertAllFieldsSet(message2);

    // In fact, the serialized forms should be exactly the same, byte-for-byte.
    assertThat(rawBytes).isEqualTo(TestUtil.getAllSet().toByteString());
  }

  @Test
  public void testDynamicMessageParsing() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TestUtil.setAllFields(builder);
    TestAllTypes message = builder.build();

    ByteString rawBytes = message.toByteString();

    Message message2 = DynamicMessage.parseFrom(TestAllTypes.getDescriptor(), rawBytes);
    reflectionTester.assertAllFieldsSetViaReflection(message2);

    // Test Parser interface.
    Message message3 = message2.getParserForType().parseFrom(rawBytes);
    reflectionTester.assertAllFieldsSetViaReflection(message3);
  }

  @Test
  public void testDynamicMessageExtensionParsing() throws Exception {
    ByteString rawBytes = TestUtil.getAllExtensionsSet().toByteString();
    Message message =
        DynamicMessage.parseFrom(
            TestAllExtensions.getDescriptor(), rawBytes, TestUtil.getFullExtensionRegistry());
    extensionsReflectionTester.assertAllFieldsSetViaReflection(message);

    // Test Parser interface.
    Message message2 =
        message.getParserForType().parseFrom(rawBytes, TestUtil.getExtensionRegistry());
    extensionsReflectionTester.assertAllFieldsSetViaReflection(message2);
  }

  @Test
  public void testDynamicMessagePackedSerialization() throws Exception {
    Message.Builder builder = DynamicMessage.newBuilder(TestPackedTypes.getDescriptor());
    packedReflectionTester.setPackedFieldsViaReflection(builder);
    Message message = builder.build();

    ByteString rawBytes = message.toByteString();
    TestPackedTypes message2 = TestPackedTypes.parseFrom(rawBytes);

    TestUtil.assertPackedFieldsSet(message2);

    // In fact, the serialized forms should be exactly the same, byte-for-byte.
    assertThat(rawBytes).isEqualTo(TestUtil.getPackedSet().toByteString());
  }

  @Test
  public void testDynamicMessagePackedEmptySerialization() throws Exception {
    Message message =
        DynamicMessage.newBuilder(TestPackedTypes.getDescriptor())
            .setField(
                TestPackedTypes.getDescriptor()
                    .findFieldByNumber(TestPackedTypes.PACKED_INT64_FIELD_NUMBER),
                new ArrayList<Long>())
            .build();

    assertThat(message.toByteString()).isEqualTo(ByteString.EMPTY);
  }

  @Test
  public void testDynamicMessagePackedParsing() throws Exception {
    TestPackedTypes.Builder builder = TestPackedTypes.newBuilder();
    TestUtil.setPackedFields(builder);
    TestPackedTypes message = builder.build();

    ByteString rawBytes = message.toByteString();

    Message message2 = DynamicMessage.parseFrom(TestPackedTypes.getDescriptor(), rawBytes);
    packedReflectionTester.assertPackedFieldsSetViaReflection(message2);

    // Test Parser interface.
    Message message3 = message2.getParserForType().parseFrom(rawBytes);
    packedReflectionTester.assertPackedFieldsSetViaReflection(message3);
  }

  @Test
  public void testGetBuilderForExtensionField() {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestAllExtensions.getDescriptor());
    Message.Builder fieldBuilder =
        builder.newBuilderForField(UnittestProto.optionalNestedMessageExtension.getDescriptor());
    final int expected = 7432;
    FieldDescriptor field =
        NestedMessage.getDescriptor().findFieldByNumber(NestedMessage.BB_FIELD_NUMBER);
    fieldBuilder.setField(field, expected);
    assertThat(fieldBuilder.build().getField(field)).isEqualTo(expected);
  }

  @Test
  public void testDynamicMessageCopy() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TestUtil.setAllFields(builder);
    TestAllTypes message = builder.build();

    DynamicMessage copy = DynamicMessage.newBuilder(message).build();
    reflectionTester.assertAllFieldsSetViaReflection(copy);

    // Test oneof behavior
    FieldDescriptor bytesField = TestAllTypes.getDescriptor().findFieldByName("oneof_bytes");
    FieldDescriptor uint32Field = TestAllTypes.getDescriptor().findFieldByName("oneof_uint32");
    assertThat(copy.hasField(bytesField)).isTrue();
    assertThat(copy.hasField(uint32Field)).isFalse();
    DynamicMessage copy2 = DynamicMessage.newBuilder(message).setField(uint32Field, 123).build();
    assertThat(copy2.hasField(bytesField)).isFalse();
    assertThat(copy2.hasField(uint32Field)).isTrue();
    assertThat(copy2.getField(uint32Field)).isEqualTo(123);
  }

  @Test
  public void testToBuilder() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    reflectionTester.setAllFieldsViaReflection(builder);
    int unknownFieldNum = 9;
    long unknownFieldVal = 90;
    builder.setUnknownFields(
        UnknownFieldSet.newBuilder()
            .addField(
                unknownFieldNum,
                UnknownFieldSet.Field.newBuilder().addVarint(unknownFieldVal).build())
            .build());
    DynamicMessage message = builder.build();

    DynamicMessage derived = message.toBuilder().build();
    reflectionTester.assertAllFieldsSetViaReflection(derived);
    assertThat(derived.getUnknownFields().getField(unknownFieldNum).getVarintList())
        .containsExactly(unknownFieldVal);
  }

  @Test
  public void testDynamicOneofMessage() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    OneofDescriptor oneof = TestAllTypes.getDescriptor().getOneofs().get(0);
    assertThat(builder.hasOneof(oneof)).isFalse();
    assertThat(builder.getOneofFieldDescriptor(oneof)).isNull();

    reflectionTester.setAllFieldsViaReflection(builder);
    assertThat(builder.hasOneof(oneof)).isTrue();
    FieldDescriptor field = oneof.getField(3);
    assertThat(builder.getOneofFieldDescriptor(oneof)).isSameInstanceAs(field);

    DynamicMessage message = builder.buildPartial();
    assertThat(message.hasOneof(oneof)).isTrue();

    DynamicMessage.Builder mergedBuilder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    FieldDescriptor mergedField = oneof.getField(0);
    mergedBuilder.setField(mergedField, 123);
    assertThat(mergedBuilder.hasField(mergedField)).isTrue();
    mergedBuilder.mergeFrom(message);
    assertThat(mergedBuilder.hasField(field)).isTrue();
    assertThat(mergedBuilder.hasField(mergedField)).isFalse();

    builder.clearOneof(oneof);
    assertThat(builder.getOneofFieldDescriptor(oneof)).isNull();
    message = builder.build();
    assertThat(message.getOneofFieldDescriptor(oneof)).isNull();
  }

  // Regression test for a bug that makes setField() not work for repeated
  // enum fields.
  @Test
  public void testSettersForRepeatedEnumField() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestAllTypes.getDescriptor());
    FieldDescriptor repeatedEnumField =
        TestAllTypes.getDescriptor().findFieldByName("repeated_nested_enum");
    EnumDescriptor enumDescriptor = TestAllTypes.NestedEnum.getDescriptor();
    builder.setField(repeatedEnumField, enumDescriptor.getValues());
    DynamicMessage message = builder.build();
    assertThat(message.getField(repeatedEnumField)).isEqualTo(enumDescriptor.getValues());
  }

  @Test
  public void testBuilderGetFieldBuilder_mapField_throwsUnsupportedOperationException() {
    final DynamicMessage.Builder builder =
        DynamicMessage.newBuilder(MessageWithMapFields.getDescriptor());
    final FieldDescriptor mapField =
        MessageWithMapFields.getDescriptor().findFieldByName("string_message_map");

    Message.Builder entryBuilder = builder.newBuilderForField(mapField);
    entryBuilder.setField(entryBuilder.getDescriptorForType().findFieldByNumber(1), "foo");
    entryBuilder.setField(
        entryBuilder.getDescriptorForType().findFieldByNumber(2),
        EmptyMessage.getDefaultInstance());
    builder.addRepeatedField(mapField, entryBuilder.build());

    assertThrows(
        UnsupportedOperationException.class,
        new ThrowingRunnable() {
          @Override
          public void run() throws Throwable {
            builder.getFieldBuilder(mapField);
          }
        });
  }

  @Test
  public void testBuilderGetRepeatedFieldBuilder_mapField_throwsUnsupportedOperationException() {
    final DynamicMessage.Builder builder =
        DynamicMessage.newBuilder(MessageWithMapFields.getDescriptor());
    final FieldDescriptor mapField =
        MessageWithMapFields.getDescriptor().findFieldByName("string_message_map");

    Message.Builder entryBuilder = builder.newBuilderForField(mapField);
    entryBuilder.setField(entryBuilder.getDescriptorForType().findFieldByNumber(1), "foo");
    entryBuilder.setField(
        entryBuilder.getDescriptorForType().findFieldByNumber(2),
        EmptyMessage.getDefaultInstance());
    builder.addRepeatedField(mapField, entryBuilder.build());

    assertThrows(
        UnsupportedOperationException.class,
        new ThrowingRunnable() {
          @Override
          public void run() throws Throwable {
            builder.getFieldBuilder(mapField);
          }
        });
  }

  @Test
  public void serialize_lazyFieldInMessageSet() throws Exception {
    ExtensionRegistry extensionRegistry = ExtensionRegistry.newInstance();
    extensionRegistry.add(TestMessageSetExtension2.messageSetExtension);
    TestMessageSetExtension2 messageSetExtension =
        TestMessageSetExtension2.newBuilder().setStr("foo").build();
    // This is a valid serialization of the above message.
    ByteString suboptimallySerializedMessageSetExtension =
        messageSetExtension.toByteString().concat(messageSetExtension.toByteString());
    DynamicMessage expectedMessage =
        DynamicMessage.newBuilder(TestMessageSet.getDescriptor())
            .setField(
                TestMessageSetExtension2.messageSetExtension.getDescriptor(), messageSetExtension)
            .build();
    // Constructed with a LazyField, for whom roundtripping the serialized form will shorten the
    // encoded form.
    // In particular, this checks matching between lazy field encoding size.
    DynamicMessage complicatedlyBuiltMessage =
        DynamicMessage.newBuilder(TestMessageSet.getDescriptor())
            .setField(
                TestMessageSetExtension2.messageSetExtension.getDescriptor(),
                new InternalLazyField(
                    DynamicMessage.getDefaultInstance(TestMessageSetExtension2.getDescriptor()),
                    extensionRegistry,
                    suboptimallySerializedMessageSetExtension))
            .build();

    DynamicMessage roundtrippedMessage =
        DynamicMessage.newBuilder(TestMessageSet.getDescriptor())
            .mergeFrom(complicatedlyBuiltMessage.toByteString(), extensionRegistry)
            .build();

    assertThat(complicatedlyBuiltMessage).isEqualTo(expectedMessage);
    assertThat(roundtrippedMessage).isEqualTo(expectedMessage);
  }

  @Test
  public void serialize_lazyFieldInNonMessageSetExtension() throws Exception {
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    registry.add(UnittestProto.optionalNestedMessageExtension);
    ExtensionRegistryLite verifyOnAccessRegistry = registry.withLazyExtensionsOverride(true);
    FieldDescriptor ext = UnittestProto.optionalNestedMessageExtension.getDescriptor();
    DynamicMessage defaultNested = DynamicMessage.getDefaultInstance(NestedMessage.getDescriptor());
    NestedMessage nested = NestedMessage.newBuilder().setBb(42).build();
    ByteString suboptimal = nested.toByteString().concat(nested.toByteString());
    ByteString corrupt = ByteString.copyFrom(new byte[] {(byte) 0xFF, (byte) 0xFF});

    DynamicMessage suboptimalMsg =
        DynamicMessage.newBuilder(TestAllExtensions.getDescriptor())
            .setField(ext, new InternalLazyField(defaultNested, registry, suboptimal))
            .build();
    ByteString serializedSuboptimal = suboptimalMsg.toByteString();
    assertThat(serializedSuboptimal).isEqualTo(expectedExtensionWire(ext.getNumber(), suboptimal));
    DynamicMessage roundtripped =
        DynamicMessage.newBuilder(TestAllExtensions.getDescriptor())
            .mergeFrom(serializedSuboptimal, registry)
            .build();
    assertThat(roundtripped.getField(ext)).isEqualTo(nested);

    DynamicMessage corruptMsg =
        DynamicMessage.newBuilder(TestAllExtensions.getDescriptor())
            .setField(ext, new InternalLazyField(defaultNested, registry, corrupt))
            .build();
    assertThat(corruptMsg.toByteString())
        .isEqualTo(expectedExtensionWire(ext.getNumber(), corrupt));
    assertThat(corruptMsg.getField(ext)).isEqualTo(defaultNested);

    DynamicMessage corruptVerifyOnAccessMsg =
        DynamicMessage.newBuilder(TestAllExtensions.getDescriptor())
            .setField(ext, new InternalLazyField(defaultNested, verifyOnAccessRegistry, corrupt))
            .build();
    assertThat(corruptVerifyOnAccessMsg.toByteString())
        .isEqualTo(expectedExtensionWire(ext.getNumber(), corrupt));
    assertThrows(
        InvalidProtobufRuntimeException.class, () -> corruptVerifyOnAccessMsg.getField(ext));
  }

  private static ByteString expectedExtensionWire(int fieldNumber, ByteString rawBytes)
      throws IOException {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream codedOut = CodedOutputStream.newInstance(out);
    codedOut.writeBytes(fieldNumber, rawBytes);
    codedOut.flush();
    return out.toByteString();
  }

  @Test
  public void hashCode_matchesGeneratedMessage_defaultInstanceWithImplicitPresence() {
    UnittestProto3.TestAllTypes proto3Default = UnittestProto3.TestAllTypes.getDefaultInstance();
    assertThat(
            DynamicMessage.getDefaultInstance(UnittestProto3.TestAllTypes.getDescriptor())
                .hashCode())
        .isEqualTo(proto3Default.hashCode());
    assertThat(
            DynamicMessage.newBuilder(UnittestProto3.TestAllTypes.getDescriptor())
                .build()
                .hashCode())
        .isEqualTo(proto3Default.hashCode());

    TestProto3Optional proto3OptionalDefault = TestProto3Optional.getDefaultInstance();
    assertThat(DynamicMessage.getDefaultInstance(TestProto3Optional.getDescriptor()).hashCode())
        .isEqualTo(proto3OptionalDefault.hashCode());
    assertThat(DynamicMessage.newBuilder(TestProto3Optional.getDescriptor()).build().hashCode())
        .isEqualTo(proto3OptionalDefault.hashCode());
  }

  @Test
  public void hashCode_matchesGeneratedMessage_proto3ImplicitAndExplicitPresenceAndOneof()
      throws Exception {
    UnittestProto3.TestAllTypes generated =
        UnittestProto3.TestAllTypes.newBuilder()
            .setOptionalInt32(100)
            .setOptionalInt64(9999999999L)
            .setOptionalFloat(2.5f)
            .setOptionalDouble(3.14)
            .setOptionalBool(true)
            .setOptionalString("hello")
            .setOptionalBytes(ByteString.copyFromUtf8("world"))
            .setOptionalNestedMessage(
                UnittestProto3.TestAllTypes.NestedMessage.getDefaultInstance())
            .setOptionalNestedEnum(UnittestProto3.TestAllTypes.NestedEnum.BAR)
            // Field 115 is declared before repeated fields 31..57 and oneof 111..114.
            .setOptionalLazyImportMessage(ImportMessage.newBuilder().setD(42).build())
            .addRepeatedString("a")
            .addRepeatedString("b")
            .addRepeatedNestedEnum(UnittestProto3.TestAllTypes.NestedEnum.FOO)
            .addRepeatedNestedEnumValue(999)
            .setOneofString("oneof_val")
            .setUnknownFields(
                UnknownFieldSet.newBuilder()
                    .addField(999, UnknownFieldSet.Field.newBuilder().addVarint(77).build())
                    .build())
            .build();

    DynamicMessage dynamicFromCopy = DynamicMessage.newBuilder(generated).build();
    DynamicMessage dynamicFromBytes =
        DynamicMessage.parseFrom(
            UnittestProto3.TestAllTypes.getDescriptor(), generated.toByteString());

    assertThat(dynamicFromCopy.hashCode()).isEqualTo(generated.hashCode());
    assertThat(dynamicFromBytes.hashCode()).isEqualTo(generated.hashCode());

    TestProto3Optional proto3Optional =
        TestProto3Optional.newBuilder()
            .setOptionalInt32(0)
            .setOptionalString("")
            .setOptionalNestedMessage(TestProto3Optional.NestedMessage.getDefaultInstance())
            .setSingularInt32(0)
            .setSingularInt64(123L)
            .build();
    assertThat(DynamicMessage.newBuilder(proto3Optional).build().hashCode())
        .isEqualTo(proto3Optional.hashCode());
    assertThat(
            DynamicMessage.parseFrom(
                    TestProto3Optional.getDescriptor(), proto3Optional.toByteString())
                .hashCode())
        .isEqualTo(proto3Optional.hashCode());
  }

  @Test
  public void hashCode_matchesGeneratedMessage_outOfOrderFieldsOneofsExtensionsAndMaps()
      throws Exception {
    ExtensionRegistry registry = TestUtil.getFullExtensionRegistry();

    TestFieldOrderings fieldOrderings =
        TestFieldOrderings.newBuilder()
            .setMyString("str")
            .setMyInt(12345L)
            .setMyFloat(1.5f)
            .setOptionalNestedMessage(
                TestFieldOrderings.NestedMessage.newBuilder().setOo(2).setBb(1).build())
            .setExtension(UnittestProto.myExtensionInt, 5)
            .setExtension(UnittestProto.myExtensionString, "ext")
            .setUnknownFields(
                UnknownFieldSet.newBuilder()
                    .addField(999, UnknownFieldSet.Field.newBuilder().addVarint(77).build())
                    .build())
            .build();
    assertThat(DynamicMessage.newBuilder(fieldOrderings).build().hashCode())
        .isEqualTo(fieldOrderings.hashCode());
    assertThat(
            DynamicMessage.parseFrom(
                    TestFieldOrderings.getDescriptor(), fieldOrderings.toByteString(), registry)
                .hashCode())
        .isEqualTo(fieldOrderings.hashCode());

    TestOneof2 oneof2 =
        TestOneof2.newBuilder()
            .setFooBytesCord(ByteString.copyFromUtf8("cord"))
            .setBarString("bar")
            .setBazInt(42)
            .setBazString("baz")
            .build();
    assertThat(DynamicMessage.newBuilder(oneof2).build().hashCode()).isEqualTo(oneof2.hashCode());
    assertThat(
            DynamicMessage.parseFrom(TestOneof2.getDescriptor(), oneof2.toByteString()).hashCode())
        .isEqualTo(oneof2.hashCode());

    TestMap testMap =
        TestMap.newBuilder()
            .putInt32ToInt32Field(1, 10)
            .putInt32ToInt32Field(2, 20)
            .putInt32ToStringField(1, "a")
            .putInt32ToEnumField(1, TestMap.EnumValue.BAR)
            .putInt32ToMessageField(1, TestMap.MessageValue.getDefaultInstance())
            .putInt32ToMessageField(2, TestMap.MessageValue.newBuilder().setValue(99).build())
            .putStringToInt32Field("k", 7)
            .build();
    assertThat(DynamicMessage.newBuilder(testMap).build().hashCode()).isEqualTo(testMap.hashCode());
    assertThat(DynamicMessage.parseFrom(TestMap.getDescriptor(), testMap.toByteString()).hashCode())
        .isEqualTo(testMap.hashCode());
  }

  @Test
  public void hashCode_matchesGeneratedMessage_unknownEnumValueInImplicitPresenceField()
      throws Exception {
    UnittestProto3.TestAllTypes generated =
        UnittestProto3.TestAllTypes.newBuilder().setOptionalNestedEnumValue(12345).build();
    DynamicMessage dynamicFromCopy = DynamicMessage.newBuilder(generated).build();
    DynamicMessage dynamicFromBytes =
        DynamicMessage.parseFrom(
            UnittestProto3.TestAllTypes.getDescriptor(), generated.toByteString());

    assertThat(dynamicFromCopy.hashCode()).isEqualTo(generated.hashCode());
    assertThat(dynamicFromBytes.hashCode()).isEqualTo(generated.hashCode());
  }

  @Test
  public void extensionRegistryAdd_defaultInstanceOfExtensionType_succeeds() throws Exception {
    FieldDescriptor extension = UnittestProto.optionalNestedMessageExtension.getDescriptor();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();

    registry.add(extension, DynamicMessage.getDefaultInstance(NestedMessage.getDescriptor()));

    TestAllExtensions message =
        TestAllExtensions.newBuilder()
            .setExtension(
                UnittestProto.optionalNestedMessageExtension,
                NestedMessage.newBuilder().setBb(42).build())
            .build();
    DynamicMessage parsed =
        DynamicMessage.parseFrom(
            TestAllExtensions.getDescriptor(), message.toByteString(), registry);
    Message parsedExtension = (Message) parsed.getField(extension);
    assertThat(parsedExtension.getDescriptorForType()).isEqualTo(NestedMessage.getDescriptor());
    assertThat(parsedExtension.toByteString())
        .isEqualTo(NestedMessage.newBuilder().setBb(42).build().toByteString());
  }

  @Test
  public void extensionRegistryAdd_generatedDefaultInstanceForEquivalentDescriptor_throws()
      throws Exception {
    // Rebuild unittest.proto in a separate pool, so its extension descriptors and message types are
    // equivalent to, but not the same objects as, the generated ones.
    Descriptors.FileDescriptor generatedFile = UnittestProto.getDescriptor();
    Descriptors.FileDescriptor rebuiltFile =
        Descriptors.FileDescriptor.buildFrom(
            generatedFile.toProto(),
            generatedFile.getDependencies().toArray(new Descriptors.FileDescriptor[0]));
    FieldDescriptor rebuiltExtension =
        rebuiltFile.findExtensionByName("optional_nested_message_extension");
    assertThat(rebuiltExtension.getMessageType())
        .isNotSameInstanceAs(NestedMessage.getDescriptor());
    ExtensionRegistry registry = ExtensionRegistry.newInstance();

    // Message types are compared by descriptor identity, so an equivalent type from another pool is
    // rejected.
    assertThrows(
        IllegalArgumentException.class,
        () -> registry.add(rebuiltExtension, NestedMessage.getDefaultInstance()));
    assertThat(registry.findImmutableExtensionByName(rebuiltExtension.getFullName())).isNull();
  }

  @Test
  public void extensionRegistryAdd_defaultInstanceOfOtherType_throws() {
    FieldDescriptor extension = UnittestProto.optionalNestedMessageExtension.getDescriptor();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();

    IllegalArgumentException e =
        assertThrows(
            IllegalArgumentException.class, () -> registry.add(extension, extension.toProto()));
    assertThat(e)
        .hasMessageThat()
        .contains(
            "default instance of type "
                + DescriptorProtos.FieldDescriptorProto.getDescriptor().getFullName()
                + " for extension "
                + extension.getFullName());
    assertThrows(
        IllegalArgumentException.class,
        () -> registry.add(extension, TestAllTypes.getDefaultInstance()));
    assertThat(registry.findImmutableExtensionByName(extension.getFullName())).isNull();
  }

  @Test
  public void extensionRegistryAdd_nullDefaultInstance_throws() {
    FieldDescriptor extension = UnittestProto.optionalNestedMessageExtension.getDescriptor();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();

    assertThrows(NullPointerException.class, () -> registry.add(extension, null));
  }

  @Test
  public void clear_resetsOneofCases_andPreservesBuiltAndClonedMessages() {
    FieldDescriptor fooInt = TestOneof2.getDescriptor().findFieldByName("foo_int");
    FieldDescriptor barString = TestOneof2.getDescriptor().findFieldByName("bar_string");
    OneofDescriptor fooOneof = fooInt.getContainingOneof();
    OneofDescriptor barOneof = barString.getContainingOneof();
    DynamicMessage.Builder builder =
        DynamicMessage.newBuilder(TestOneof2.getDescriptor())
            .setField(fooInt, 1)
            .setField(barString, "bar");
    DynamicMessage builtBeforeClear = builder.build();
    DynamicMessage.Builder clonedBeforeClear = builder.clone();

    builder.clear();

    assertThat(builder.hasOneof(fooOneof)).isFalse();
    assertThat(builder.getOneofFieldDescriptor(fooOneof)).isNull();
    assertThat(builder.hasOneof(barOneof)).isFalse();
    assertThat(builder.getOneofFieldDescriptor(barOneof)).isNull();

    DynamicMessage builtAfterClear = builder.build();
    assertThat(builtAfterClear.hasOneof(fooOneof)).isFalse();
    assertThat(builtAfterClear.getOneofFieldDescriptor(fooOneof)).isNull();
    assertThat(builtAfterClear.hasOneof(barOneof)).isFalse();
    assertThat(builtAfterClear.getOneofFieldDescriptor(barOneof)).isNull();

    assertThat(builtBeforeClear.getOneofFieldDescriptor(fooOneof)).isSameInstanceAs(fooInt);
    assertThat(builtBeforeClear.getOneofFieldDescriptor(barOneof)).isSameInstanceAs(barString);
    assertThat(clonedBeforeClear.getOneofFieldDescriptor(fooOneof)).isSameInstanceAs(fooInt);
    assertThat(clonedBeforeClear.getOneofFieldDescriptor(barOneof)).isSameInstanceAs(barString);
  }

  private static ByteString createUnknownFieldsPayload(int unknownFieldCount) throws IOException {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream coded = CodedOutputStream.newInstance(out);
    for (int i = 0; i < unknownFieldCount; i++) {
      coded.writeUInt64(1000 + i, 1L);
    }
    coded.flush();
    return out.toByteString();
  }

  private static ByteString createRepeatedSubmessageWire(
      int fieldNumber, ByteString firstPayload, int repeatCount) throws IOException {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream coded = CodedOutputStream.newInstance(out);
    coded.writeBytes(fieldNumber, firstPayload);
    for (int i = 0; i < repeatCount; i++) {
      coded.writeBytes(fieldNumber, ByteString.EMPTY);
    }
    coded.flush();
    return out.toByteString();
  }

  private static ByteString createUnknownVarintWire(int fieldNumber, long value)
      throws IOException {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream coded = CodedOutputStream.newInstance(out);
    coded.writeUInt64(fieldNumber, value);
    coded.flush();
    return out.toByteString();
  }

  @Test(timeout = 10_000L)
  public void parseFrom_repeatedSingularSubmessageWithUnknownFields_completesInLinearTime()
      throws Exception {
    final int unknownFieldCount = 5_000;
    final int repeatCount = 10_000;
    ByteString unknownPayload = createUnknownFieldsPayload(unknownFieldCount);
    ByteString submessageWire =
        createRepeatedSubmessageWire(
            TestAllTypes.OPTIONAL_NESTED_MESSAGE_FIELD_NUMBER, unknownPayload, repeatCount);

    DynamicMessage parsed =
        DynamicMessage.parseFrom(
            TestAllTypes.getDescriptor(), submessageWire, ExtensionRegistry.getEmptyRegistry());
    FieldDescriptor nestedField =
        TestAllTypes.getDescriptor()
            .findFieldByNumber(TestAllTypes.OPTIONAL_NESTED_MESSAGE_FIELD_NUMBER);
    Message nested = (Message) parsed.getField(nestedField);
    assertThat(nested.getUnknownFields().asMap()).hasSize(unknownFieldCount);
  }

  @Test(timeout = 10_000L)
  public void parseFrom_repeatedSingularGroupWithUnknownFields_completesInLinearTime()
      throws Exception {
    final int unknownFieldCount = 5_000;
    final int repeatCount = 10_000;
    ByteString unknownPayload = createUnknownFieldsPayload(unknownFieldCount);
    ByteString.Output groupOut = ByteString.newOutput();
    CodedOutputStream groupCoded = CodedOutputStream.newInstance(groupOut);
    groupCoded.writeTag(TestAllTypes.OPTIONALGROUP_FIELD_NUMBER, WireFormat.WIRETYPE_START_GROUP);
    groupCoded.writeRawBytes(unknownPayload);
    groupCoded.writeTag(TestAllTypes.OPTIONALGROUP_FIELD_NUMBER, WireFormat.WIRETYPE_END_GROUP);
    for (int i = 0; i < repeatCount; i++) {
      groupCoded.writeTag(TestAllTypes.OPTIONALGROUP_FIELD_NUMBER, WireFormat.WIRETYPE_START_GROUP);
      groupCoded.writeTag(TestAllTypes.OPTIONALGROUP_FIELD_NUMBER, WireFormat.WIRETYPE_END_GROUP);
    }
    groupCoded.flush();

    DynamicMessage parsedGroup =
        DynamicMessage.parseFrom(
            TestAllTypes.getDescriptor(),
            groupOut.toByteString(),
            ExtensionRegistry.getEmptyRegistry());
    FieldDescriptor groupField =
        TestAllTypes.getDescriptor().findFieldByNumber(TestAllTypes.OPTIONALGROUP_FIELD_NUMBER);
    assertThat(((Message) parsedGroup.getField(groupField)).getUnknownFields().asMap())
        .hasSize(unknownFieldCount);
  }

  @Test(timeout = 10_000L)
  public void parseFrom_repeatedDynamicExtensionWithUnknownFields_completesInLinearTime()
      throws Exception {
    final int unknownFieldCount = 5_000;
    final int repeatCount = 10_000;
    FieldDescriptor extField = UnittestProto.optionalNestedMessageExtension.getDescriptor();
    ByteString unknownPayload = createUnknownFieldsPayload(unknownFieldCount);
    ByteString extensionWire =
        createRepeatedSubmessageWire(extField.getNumber(), unknownPayload, repeatCount);

    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    registry.add(extField, DynamicMessage.getDefaultInstance(NestedMessage.getDescriptor()));
    TestAllExtensions parsedExt = TestAllExtensions.parseFrom(extensionWire, registry);
    Message extVal = (Message) parsedExt.getField(extField);
    assertThat(extVal.getUnknownFields().asMap()).hasSize(unknownFieldCount);
  }

  @Test
  public void unknownFields_buildAndClone_snapshotPendingBuilderWithoutAliasing() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestEmptyMessage.getDescriptor());
    UnknownFieldSet.Builder ufsBuilder = builder.getUnknownFieldSetBuilder();
    assertThat(builder.getUnknownFieldSetBuilder()).isSameInstanceAs(ufsBuilder);

    builder.mergeFrom(createUnknownVarintWire(10, 42L), ExtensionRegistry.getEmptyRegistry());
    assertThat(builder.getUnknownFieldSetBuilder()).isSameInstanceAs(ufsBuilder);

    DynamicMessage builtPartial = builder.buildPartial();
    DynamicMessage built = builder.build();
    DynamicMessage.Builder cloned = builder.clone();

    builder.mergeUnknownFields(
        UnknownFieldSet.newBuilder()
            .addField(11, UnknownFieldSet.Field.newBuilder().addVarint(99L).build())
            .build());
    assertThat(builder.getUnknownFields().asMap()).hasSize(2);
    assertThat(builtPartial.getUnknownFields().asMap()).hasSize(1);
    assertThat(built.getUnknownFields().asMap()).hasSize(1);
    assertThat(cloned.getUnknownFields().asMap()).hasSize(1);
  }

  @Test
  public void unknownFields_setUnknownFields_replacesPendingBuilder() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestEmptyMessage.getDescriptor());
    builder.mergeFrom(createUnknownVarintWire(10, 42L), ExtensionRegistry.getEmptyRegistry());

    UnknownFieldSet replacement =
        UnknownFieldSet.newBuilder()
            .addField(12, UnknownFieldSet.Field.newBuilder().addVarint(7L).build())
            .build();
    builder.setUnknownFields(replacement);
    assertThat(builder.build().getUnknownFields()).isEqualTo(replacement);
  }

  @Test
  public void unknownFields_clear_resetsPendingBuilder() throws Exception {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestEmptyMessage.getDescriptor());
    builder.mergeFrom(createUnknownVarintWire(10, 42L), ExtensionRegistry.getEmptyRegistry());

    builder.clear();
    assertThat(builder.getUnknownFields().isEmpty()).isTrue();
  }

  @Test
  public void unknownFields_mergeUnknownFields_handlesEmptyAndAppendsWithoutMutatingInput() {
    DynamicMessage.Builder builder = DynamicMessage.newBuilder(TestEmptyMessage.getDescriptor());
    UnknownFieldSet first =
        UnknownFieldSet.newBuilder()
            .addField(12, UnknownFieldSet.Field.newBuilder().addVarint(7L).build())
            .build();

    builder.mergeUnknownFields(UnknownFieldSet.getDefaultInstance());
    assertThat(builder.getUnknownFields().isEmpty()).isTrue();

    builder.mergeUnknownFields(first);
    assertThat(builder.getUnknownFields()).isEqualTo(first);

    builder.mergeUnknownFields(UnknownFieldSet.getDefaultInstance());
    assertThat(builder.getUnknownFields()).isEqualTo(first);

    builder.mergeUnknownFields(
        UnknownFieldSet.newBuilder()
            .addField(13, UnknownFieldSet.Field.newBuilder().addVarint(8L).build())
            .build());
    assertThat(builder.getUnknownFields().asMap()).hasSize(2);
    assertThat(first.asMap()).hasSize(1);
  }

  @Test
  public void unknownFields_uninitializedBuildAndParseFrom_failWithPendingBuilder()
      throws Exception {
    ByteString.Output reqOut = ByteString.newOutput();
    CodedOutputStream reqCoded = CodedOutputStream.newInstance(reqOut);
    reqCoded.writeBytes(TestRequiredForeign.OPTIONAL_MESSAGE_FIELD_NUMBER, ByteString.EMPTY);
    reqCoded.writeUInt64(999, 1L);
    reqCoded.flush();
    ByteString uninitBytes = reqOut.toByteString();

    DynamicMessage.Builder uninitBuilder =
        DynamicMessage.newBuilder(TestRequiredForeign.getDescriptor())
            .mergeFrom(uninitBytes, ExtensionRegistry.getEmptyRegistry());
    assertThrows(UninitializedMessageException.class, uninitBuilder::build);
    assertThrows(
        InvalidProtocolBufferException.class,
        () ->
            DynamicMessage.parseFrom(
                TestRequiredForeign.getDescriptor(),
                uninitBytes,
                ExtensionRegistry.getEmptyRegistry()));
  }
}
