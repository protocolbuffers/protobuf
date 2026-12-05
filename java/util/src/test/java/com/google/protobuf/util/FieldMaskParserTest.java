// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf.util;

import static com.google.common.truth.Truth.assertThat;
import static org.junit.Assert.assertThrows;

import com.google.common.collect.ImmutableList;
import com.google.protobuf.ByteString;
import com.google.protobuf.CodedOutputStream;
import com.google.protobuf.DescriptorProtos.DescriptorProto;
import com.google.protobuf.DescriptorProtos.FieldDescriptorProto;
import com.google.protobuf.DescriptorProtos.FileDescriptorProto;
import com.google.protobuf.DescriptorProtos.OneofDescriptorProto;
import com.google.protobuf.Descriptors.Descriptor;
import com.google.protobuf.Descriptors.DescriptorValidationException;
import com.google.protobuf.Descriptors.EnumValueDescriptor;
import com.google.protobuf.Descriptors.FieldDescriptor;
import com.google.protobuf.Descriptors.FileDescriptor;
import com.google.protobuf.DynamicMessage;
import com.google.protobuf.ExtensionRegistry;
import com.google.protobuf.ExtensionRegistryLite;
import com.google.protobuf.FieldMask;
import com.google.protobuf.InvalidProtocolBufferException;
import com.google.protobuf.Message;
import com.google.protobuf.UnknownFieldSet;
import com.google.protobuf.WireFormat;
import com.google.protobuf.util.proto.FieldMaskParserTestProto.MapValue;
import com.google.protobuf.util.proto.FieldMaskParserTestProto.MapsAndOneof;
import com.google.protobuf.util.proto.JsonTestProto.TestMap;
import proto2_unittest.UnittestProto;
import proto2_unittest.UnittestProto.ForeignMessage;
import proto2_unittest.UnittestProto.NestedTestAllTypes;
import proto2_unittest.UnittestProto.TestAllExtensions;
import proto2_unittest.UnittestProto.TestAllTypes;
import proto2_unittest.UnittestProto.TestChildExtension;
import proto2_unittest.UnittestProto.TestPackedTypes;
import proto2_unittest.UnittestProto.TestRequired;
import proto2_unittest.UnittestProto.TestUnpackedTypes;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

// OSS github/java/util/BUILD.bazel omits TestParameterInjector; loops test dynamic fields/pairs.
@SuppressWarnings("LoopToTestParameter")
@RunWith(JUnit4.class)
public final class FieldMaskParserTest {

  private static final TestAllTypes ALL_TYPES = (TestAllTypes) fill(TestAllTypes.newBuilder());
  private static final NestedTestAllTypes NESTED =
      (NestedTestAllTypes) fill(NestedTestAllTypes.newBuilder());

  @Test
  public void everyFieldOfTestAllTypes_matchesFullParseThenMask() throws Exception {
    for (FieldDescriptor field : TestAllTypes.getDescriptor().getFields()) {
      assertMatchesReference(ALL_TYPES, field.getName());
      assertMatchesFieldMaskUtil(ALL_TYPES, field.getName());
    }
  }

  @Test
  public void everyPairOfTestAllTypesFields_matchesFullParseThenMask() throws Exception {
    List<FieldDescriptor> fields = TestAllTypes.getDescriptor().getFields();
    byte[] data = ALL_TYPES.toByteArray();
    for (int i = 0; i < fields.size(); i++) {
      for (int j = i + 1; j < fields.size(); j++) {
        FieldMask mask = mask(fields.get(i).getName(), fields.get(j).getName());
        assertThat(FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask).parse(data))
            .isEqualTo(project(ALL_TYPES, mask));
      }
    }
  }

  @Test
  public void nestedSubfields_matchFieldMaskUtil() throws Exception {
    String[][] masks = {
      {"payload.optional_int32"},
      {"payload.optional_nested_message"},
      {"payload.optional_nested_message.bb", "payload.optional_string"},
      {"child.payload.optional_string", "child.child"},
      {"child.child.payload.optional_foreign_message.c"},
      {"lazy_child.payload.optional_int64", "eager_child.repeated_string"},
      {"payload.optionalgroup.a"},
      {"payload.optional_nested_message", "payload.optional_nested_message.bb"},
      {"payload.optional_nested_message.bb", "payload.optional_nested_message"},
    };
    for (String[] paths : masks) {
      assertMatchesReference(NESTED, paths);
      assertMatchesFieldMaskUtil(NESTED, paths);
    }
  }

  @Test
  public void repeatedMessageSubfields_appliedToEveryElement() throws Exception {
    assertMatchesReference(NESTED, "repeated_child.payload.optional_int32");
    assertMatchesReference(NESTED, "repeated_child.child.payload", "payload.repeated_bytes");
    assertMatchesReference(NESTED, "payload.repeated_nested_message.bb");
    assertMatchesReference(NESTED, "payload.repeatedgroup.a");

    NestedTestAllTypes result =
        FieldMaskParser.create(
                NestedTestAllTypes.getDefaultInstance(),
                mask("repeated_child.payload.optional_int32"))
            .parse(NESTED.toByteArray());
    assertThat(result.getRepeatedChildCount()).isEqualTo(2);
    assertThat(result.getRepeatedChild(1).getPayload())
        .isEqualTo(
            TestAllTypes.newBuilder()
                .setOptionalInt32(NESTED.getRepeatedChild(1).getPayload().getOptionalInt32())
                .build());
  }

  @Test
  public void groups() throws Exception {
    assertMatchesReference(ALL_TYPES, "optionalgroup");
    assertMatchesReference(ALL_TYPES, "optionalgroup.a");
    assertMatchesReference(ALL_TYPES, "repeatedgroup");
    assertMatchesReference(ALL_TYPES, "repeatedgroup.a", "optional_int32");
  }

  @Test
  public void maps() throws Exception {
    TestMap map = (TestMap) fill(TestMap.newBuilder());
    assertThat(map.getInt32ToMessageMapCount()).isEqualTo(2);
    assertMatchesReference(map, "int32_to_message_map");
    assertMatchesReference(map, "string_to_int32_map", "int32_to_bytes_map");
    for (String path : new String[] {"int32_to_message_map.value", "int32_to_message_map.key"}) {
      FieldMask mask = mask(path);
      assertThrows(
          IllegalArgumentException.class,
          () -> FieldMaskParser.create(TestMap.getDefaultInstance(), mask));
    }
  }

  @Test
  public void partiallySelectedOneof_withWhollySelectedMaps() throws Exception {
    byte[] data =
        concat(
            MapsAndOneof.newBuilder()
                .setA(1)
                .putScalarMap(1, "one")
                .putScalarMap(2, "two")
                .putMessageMap("x", MapValue.newBuilder().setC(1).setD(2).build())
                .build(),
            MapsAndOneof.newBuilder()
                .setB("b")
                .putScalarMap(2, "deux")
                .putMessageMap("y", MapValue.newBuilder().setC(3).build())
                .build());
    MapsAndOneof full = MapsAndOneof.parseFrom(data, emptyRegistry());
    FieldMask mask = mask("scalar_map", "message_map", "a");
    assertThat(parsesWholeMessage(MapsAndOneof.getDefaultInstance(), "scalar_map", "a")).isTrue();
    MapsAndOneof result =
        parseAllWays(MapsAndOneof.getDefaultInstance(), data, mask, emptyRegistry());
    assertThat(result).isEqualTo(project(full, mask));
    assertThat(result.getScalarMapMap()).containsExactly(1, "one", 2, "deux");
    assertThat(result.getMessageMapMap()).isEqualTo(full.getMessageMapMap());
    assertThat(result.hasA()).isFalse(); // Cleared by the later b.
  }

  @Test
  public void parsesWholeMessage_onlyForPartiallySelectedRealOneofs() throws Exception {
    List<String> allOneofMembers = new ArrayList<>();
    for (FieldDescriptor field : TestAllTypes.getDescriptor().getRealOneofs().get(0).getFields()) {
      allOneofMembers.add(field.getName());
    }
    assertThat(parsesWholeMessage(TestAllTypes.getDefaultInstance(), "optional_int32")).isFalse();
    assertThat(parsesWholeMessage(TestAllTypes.getDefaultInstance(), "oneof_uint32")).isTrue();
    assertThat(
            parsesWholeMessage(
                TestAllTypes.getDefaultInstance(), allOneofMembers.toArray(new String[0])))
        .isFalse();
    assertThat(parsesWholeMessage(NestedTestAllTypes.getDefaultInstance(), "payload")).isFalse();
    assertThat(
            parsesWholeMessage(
                NestedTestAllTypes.getDefaultInstance(), "child.payload.oneof_string"))
        .isTrue();

    // Proto3 optional fields are in synthetic oneofs, which do not need the fallback.
    DynamicMessage proto3 = DynamicMessage.getDefaultInstance(PROTO3_OPTIONAL);
    assertThat(proto3.getDescriptorForType().getOneofs()).hasSize(1);
    assertThat(parsesWholeMessage(proto3, "x")).isFalse();
    assertThat(parsesWholeMessage(proto3, "y")).isFalse();
  }

  @Test
  public void packedDataForUnpackedFieldsAndViceVersa() throws Exception {
    TestPackedTypes packed = (TestPackedTypes) fill(TestPackedTypes.newBuilder());
    TestUnpackedTypes unpacked = TestUnpackedTypes.parseFrom(packed.toByteArray(), emptyRegistry());
    assertThat(unpacked.getUnpackedInt32Count()).isEqualTo(2);
    assertMatches(
        TestUnpackedTypes.getDefaultInstance(),
        packed.toByteArray(),
        mask("unpacked_int32", "unpacked_enum", "unpacked_double"),
        project(unpacked, mask("unpacked_int32", "unpacked_enum", "unpacked_double")));

    TestPackedTypes repacked = TestPackedTypes.parseFrom(unpacked.toByteArray(), emptyRegistry());
    assertMatches(
        TestPackedTypes.getDefaultInstance(),
        unpacked.toByteArray(),
        mask("packed_sint64", "packed_bool"),
        project(repacked, mask("packed_sint64", "packed_bool")));
  }

  @Test
  public void oneof_unselectedMemberSet_nothingSelected() throws Exception {
    TestAllTypes message = TestAllTypes.newBuilder().setOneofString("x").build();
    assertThat(parse(message, "oneof_uint32")).isEqualTo(TestAllTypes.getDefaultInstance());
    assertMatchesReference(message, "oneof_uint32");
  }

  @Test
  public void oneof_laterUnselectedMemberClearsEarlierSelectedMember() throws Exception {
    byte[] data =
        concat(
            TestAllTypes.newBuilder().setOneofUint32(1).setOptionalInt32(5).build(),
            TestAllTypes.newBuilder().setOneofNestedMessage(nested(3)).setOptionalInt64(7).build(),
            TestAllTypes.newBuilder().setOneofUint32(2).build(),
            TestAllTypes.newBuilder().setOptionalInt32(6).setOneofString("x").build(),
            TestAllTypes.newBuilder().setOptionalSint32(8).build());
    TestAllTypes full = TestAllTypes.parseFrom(data, emptyRegistry());
    assertThat(full.hasOneofString()).isTrue();
    for (String[] paths :
        new String[][] {
          {"oneof_uint32"},
          {"oneof_uint32", "optional_int32"},
          {"oneof_uint32", "oneof_nested_message", "optional_sint32"},
          {"oneof_nested_message.bb", "optional_int32"},
          {"oneof_string"},
        }) {
      assertMatches(
          TestAllTypes.getDefaultInstance(), data, mask(paths), project(full, mask(paths)));
    }
  }

  @Test
  public void oneof_laterSelectedMemberWins() throws Exception {
    byte[] data =
        concat(
            TestAllTypes.newBuilder().setOneofString("x").build(),
            TestAllTypes.newBuilder().setOneofUint32(2).build());
    assertThat(parse(TestAllTypes.getDefaultInstance(), data, "oneof_uint32"))
        .isEqualTo(TestAllTypes.newBuilder().setOneofUint32(2).build());
  }

  @Test
  public void oneof_inRepeatedOccurrencesOfSingularSubmessage() throws Exception {
    NestedTestAllTypes first =
        NestedTestAllTypes.newBuilder()
            .setPayload(TestAllTypes.newBuilder().setOneofUint32(1).setOptionalInt32(2))
            .setChild(
                NestedTestAllTypes.newBuilder()
                    .setPayload(TestAllTypes.newBuilder().setOneofNestedMessage(nested(4))))
            .build();
    NestedTestAllTypes second =
        NestedTestAllTypes.newBuilder()
            .setPayload(TestAllTypes.newBuilder().setOneofString("x"))
            .setChild(
                NestedTestAllTypes.newBuilder()
                    .setPayload(TestAllTypes.newBuilder().setOneofBytes(ByteString.EMPTY)))
            .build();
    for (byte[] data : ImmutableList.of(concat(first, second), concat(second, first))) {
      NestedTestAllTypes full = NestedTestAllTypes.parseFrom(data, emptyRegistry());
      for (String[] paths :
          new String[][] {
            {"payload.oneof_uint32"},
            {"payload.oneof_uint32", "payload.optional_int32"},
            {"child.payload.oneof_nested_message"},
            {"child.payload.oneof_nested_message.bb", "payload.oneof_string"},
          }) {
        assertMatches(
            NestedTestAllTypes.getDefaultInstance(), data, mask(paths), project(full, mask(paths)));
      }
    }
  }

  @Test
  public void oneof_inRepeatedElementWithDuplicateSubmessages() throws Exception {
    byte[] element =
        concat(
            NestedTestAllTypes.newBuilder()
                .setPayload(TestAllTypes.newBuilder().setOneofUint32(1))
                .build(),
            NestedTestAllTypes.newBuilder()
                .setPayload(TestAllTypes.newBuilder().setOneofString("x"))
                .build());
    ByteArrayOutputStream bytes = new ByteArrayOutputStream();
    CodedOutputStream output = CodedOutputStream.newInstance(bytes);
    output.writeByteArray(NestedTestAllTypes.REPEATED_CHILD_FIELD_NUMBER, element);
    output.writeByteArray(
        NestedTestAllTypes.REPEATED_CHILD_FIELD_NUMBER,
        NestedTestAllTypes.newBuilder()
            .setPayload(TestAllTypes.newBuilder().setOneofUint32(3))
            .build()
            .toByteArray());
    output.flush();
    byte[] data = bytes.toByteArray();
    NestedTestAllTypes full = NestedTestAllTypes.parseFrom(data, emptyRegistry());
    FieldMask mask = mask("repeated_child.payload.oneof_uint32");
    assertMatches(NestedTestAllTypes.getDefaultInstance(), data, mask, project(full, mask));
  }

  @Test
  public void oneof_unselectedMemberWithWrongWireType_doesNotClearSelectedMember()
      throws Exception {
    byte[] data =
        join(
            TestAllTypes.newBuilder().setOneofUint32(1).build().toByteArray(),
            varints(tag(TestAllTypes.ONEOF_STRING_FIELD_NUMBER, WireFormat.WIRETYPE_VARINT), 5));
    TestAllTypes full = TestAllTypes.parseFrom(data, emptyRegistry());
    assertThat(full.getOneofUint32()).isEqualTo(1);
    FieldMask mask = mask("oneof_uint32");
    assertMatches(TestAllTypes.getDefaultInstance(), data, mask, project(full, mask));

    // The same in a repeated singular submessage, where an unselected member with the right wire
    // type would be kept and cleared after parsing.
    byte[] nested =
        join(
            NestedTestAllTypes.newBuilder()
                .setPayload(TestAllTypes.newBuilder().setOneofUint32(1))
                .build()
                .toByteArray(),
            lengthDelimited(
                NestedTestAllTypes.PAYLOAD_FIELD_NUMBER,
                varints(
                    tag(TestAllTypes.ONEOF_STRING_FIELD_NUMBER, WireFormat.WIRETYPE_VARINT), 5)));
    NestedTestAllTypes fullNested = NestedTestAllTypes.parseFrom(nested, emptyRegistry());
    assertThat(fullNested.getPayload().getOneofUint32()).isEqualTo(1);
    FieldMask nestedMask = mask("payload.oneof_uint32");
    assertMatches(
        NestedTestAllTypes.getDefaultInstance(),
        nested,
        nestedMask,
        project(fullNested, nestedMask));
  }

  @Test
  public void oneof_selectedMemberWithWrongWireType() throws Exception {
    byte[] data =
        join(
            varints(
                tag(TestAllTypes.ONEOF_UINT32_FIELD_NUMBER, WireFormat.WIRETYPE_LENGTH_DELIMITED),
                0),
            TestAllTypes.newBuilder().setOneofString("x").build().toByteArray());
    TestAllTypes full = TestAllTypes.parseFrom(data, emptyRegistry());
    assertThat(full.hasOneofString()).isTrue();
    assertThat(full.getUnknownFields().hasField(TestAllTypes.ONEOF_UINT32_FIELD_NUMBER)).isTrue();
    assertMatches(
        TestAllTypes.getDefaultInstance(),
        data,
        mask("oneof_uint32"),
        project(full, mask("oneof_uint32")));
  }

  @Test
  public void repeatedSubmessages_highFieldNumbersAndMoreThan64SubMasks() throws Exception {
    List<String> paths = new ArrayList<>();
    for (int number = 100; number < 170; number++) {
      paths.add("f" + number + ".optional_int32");
    }
    paths.add("f169.oneof_uint32");
    paths.add("f105.oneof_uint32");
    FieldMask mask = mask(paths.toArray(new String[0]));
    byte[] data =
        join(
            lengthDelimited(
                169, TestAllTypes.newBuilder().setOneofUint32(1).setOptionalInt32(1).build()),
            lengthDelimited(105, TestAllTypes.newBuilder().setOneofUint32(2).build()),
            lengthDelimited(169, TestAllTypes.newBuilder().setOneofString("x").build()),
            lengthDelimited(
                150, TestAllTypes.newBuilder().setOptionalInt32(3).setOptionalInt64(4).build()),
            lengthDelimited(105, TestAllTypes.newBuilder().setOptionalInt32(5).build()));
    Message full = DynamicMessage.parseFrom(WIDE, data, ExtensionRegistry.getEmptyRegistry());
    Message result =
        parseAllWays(DynamicMessage.getDefaultInstance(WIDE), data, mask, emptyRegistry());
    assertThat(result).isEqualTo(project(full, mask));
    Message f169 = (Message) result.getField(WIDE.findFieldByName("f169"));
    assertThat(f169.getAllFields()).hasSize(1); // Only optional_int32; oneof_uint32 was cleared.
    Message f105 = (Message) result.getField(WIDE.findFieldByName("f105"));
    assertThat(f105.getAllFields()).hasSize(2);
  }

  @Test
  public void submessagesInNonAscendingFieldNumberOrder_mappedToCorrectChildMasks()
      throws Exception {
    // Field numbers 5, 4, 3, 2, 1 in strictly descending order with distinct child masks.
    String[] nestedPaths = {
      "eager_child.optional_int64",
      "lazy_child.payload.optional_int32",
      "repeated_child.payload.optional_string",
      "payload.optional_nested_message.bb",
      "child.payload.optional_sint32",
    };
    assertThat(parsesWholeMessage(NestedTestAllTypes.getDefaultInstance(), nestedPaths)).isFalse();
    assertMatchesReference(NESTED, nestedPaths);

    // High field numbers (>= 64) in reverse order without partial oneofs (wire-filter fast path).
    List<String> widePaths = new ArrayList<>();
    for (int number = 169; number >= 100; number--) {
      if (number % 3 == 0) {
        widePaths.add("f" + number + ".optional_int32");
      } else if (number % 3 == 1) {
        widePaths.add("f" + number + ".optional_string");
      } else {
        widePaths.add("f" + number + ".optional_nested_message.bb");
      }
    }
    String[] widePathArray = widePaths.toArray(new String[0]);
    FieldMask wideMask = mask(widePathArray);
    assertThat(parsesWholeMessage(DynamicMessage.getDefaultInstance(WIDE), widePathArray))
        .isFalse();
    byte[] data =
        join(
            lengthDelimited(
                100,
                TestAllTypes.newBuilder()
                    .setOptionalInt32(1)
                    .setOptionalString("keep100")
                    .setOptionalNestedMessage(nested(10))
                    .build()),
            lengthDelimited(
                120,
                TestAllTypes.newBuilder()
                    .setOptionalInt32(120)
                    .setOptionalString("drop120")
                    .setOptionalNestedMessage(nested(20))
                    .build()),
            lengthDelimited(
                150,
                TestAllTypes.newBuilder()
                    .setOptionalInt32(150)
                    .setOptionalString("drop150")
                    .setOptionalNestedMessage(nested(50))
                    .build()),
            lengthDelimited(
                167,
                TestAllTypes.newBuilder()
                    .setOptionalInt32(167)
                    .setOptionalString("drop167")
                    .setOptionalNestedMessage(nested(67))
                    .build()),
            lengthDelimited(
                169,
                TestAllTypes.newBuilder()
                    .setOptionalInt32(169)
                    .setOptionalString("keep169")
                    .setOptionalNestedMessage(nested(69))
                    .build()));
    Message full = DynamicMessage.parseFrom(WIDE, data, ExtensionRegistry.getEmptyRegistry());
    assertMatches(DynamicMessage.getDefaultInstance(WIDE), data, wideMask, project(full, wideMask));
  }

  @Test
  public void duplicateSingularSubmessages_areMerged() throws Exception {
    byte[] data =
        concat(
            NestedTestAllTypes.newBuilder()
                .setPayload(
                    TestAllTypes.newBuilder()
                        .setOptionalInt32(1)
                        .addRepeatedInt32(1)
                        .setOptionalForeignMessage(ForeignMessage.newBuilder().setC(1))
                        .setOptionalString("dropped"))
                .build(),
            NestedTestAllTypes.newBuilder()
                .setPayload(
                    TestAllTypes.newBuilder()
                        .setOptionalInt64(2)
                        .addRepeatedInt32(2)
                        .setOptionalForeignMessage(ForeignMessage.newBuilder().setD(5)))
                .build());
    NestedTestAllTypes full = NestedTestAllTypes.parseFrom(data, emptyRegistry());
    FieldMask mask =
        mask(
            "payload.optional_int32",
            "payload.optional_int64",
            "payload.repeated_int32",
            "payload.optional_foreign_message");
    NestedTestAllTypes result =
        parseAllWays(NestedTestAllTypes.getDefaultInstance(), data, mask, emptyRegistry());
    assertThat(result).isEqualTo(project(full, mask));
    assertThat(result.getPayload().getRepeatedInt32List()).containsExactly(1, 2).inOrder();
    assertThat(result.getPayload().getOptionalForeignMessage())
        .isEqualTo(ForeignMessage.newBuilder().setC(1).setD(5).build());
  }

  @Test
  public void unknownFields_keptOnlyInsideWhollySelectedFields() throws Exception {
    UnknownFieldSet unknown =
        UnknownFieldSet.newBuilder()
            .addField(9999, UnknownFieldSet.Field.newBuilder().addVarint(5).build())
            .addField(
                40, UnknownFieldSet.Field.newBuilder().addLengthDelimited(ByteString.EMPTY).build())
            .build();
    TestAllTypes message =
        ALL_TYPES.toBuilder()
            .setUnknownFields(unknown)
            .setOptionalNestedMessage(
                ALL_TYPES.getOptionalNestedMessage().toBuilder().setUnknownFields(unknown))
            .build();
    TestAllTypes result = parse(message, "optional_nested_message", "optional_int32");
    assertThat(result.getUnknownFields()).isEqualTo(UnknownFieldSet.getDefaultInstance());
    assertThat(result.getOptionalNestedMessage().getUnknownFields()).isEqualTo(unknown);
    assertMatchesReference(message, "optional_nested_message", "optional_int32");
    assertMatchesFieldMaskUtil(message, "optional_nested_message", "optional_int32");
  }

  @Test
  public void unknownValueOfClosedEnum_keptAsUnknownField() throws Exception {
    byte[] data =
        varints(
            tag(TestAllTypes.OPTIONAL_NESTED_ENUM_FIELD_NUMBER, WireFormat.WIRETYPE_VARINT), 99);
    TestAllTypes full = TestAllTypes.parseFrom(data, emptyRegistry());
    assertThat(full.hasOptionalNestedEnum()).isFalse();
    assertMatches(TestAllTypes.getDefaultInstance(), data, mask("optional_nested_enum"), full);
  }

  @Test
  public void emptyMask_returnsDefaultInstance() throws Exception {
    assertThat(parse(ALL_TYPES)).isEqualTo(TestAllTypes.getDefaultInstance());
  }

  @Test
  public void everyTopLevelField_returnsFullMessage() throws Exception {
    List<String> paths = new ArrayList<>();
    for (FieldDescriptor field : NestedTestAllTypes.getDescriptor().getFields()) {
      paths.add(field.getName());
    }
    assertThat(parse(NESTED, paths.toArray(new String[0]))).isEqualTo(NESTED);
  }

  @Test
  public void extensionsInsideSelectedFields_useExtensionRegistry() throws Exception {
    TestChildExtension message =
        TestChildExtension.newBuilder()
            .setA("a")
            .setB("b")
            .setOptionalExtension(
                TestAllExtensions.newBuilder()
                    .setExtension(UnittestProto.optionalInt32Extension, 5)
                    .setExtension(UnittestProto.optionalStringExtension, "s"))
            .build();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    UnittestProto.registerAllExtensions(registry);
    FieldMask mask = mask("optional_extension", "a");
    TestChildExtension expected = message.toBuilder().clearB().build();
    assertThat(
            parseAllWays(
                TestChildExtension.getDefaultInstance(), message.toByteArray(), mask, registry))
        .isEqualTo(expected);

    TestChildExtension withoutRegistry = parse(message, "optional_extension");
    assertThat(
            withoutRegistry
                .getOptionalExtension()
                .hasExtension(UnittestProto.optionalInt32Extension))
        .isFalse();
    assertThat(withoutRegistry.getOptionalExtension().getUnknownFields().asMap()).hasSize(2);
  }

  @Test
  public void requiredFields_notChecked() throws Exception {
    TestRequired message = TestRequired.newBuilder().setA(1).setB(2).setC(3).setDummy2(4).build();
    TestRequired result = parse(message, "dummy2");
    assertThat(result.isInitialized()).isFalse();
    assertThat(result).isEqualTo(TestRequired.newBuilder().setDummy2(4).buildPartial());
  }

  @Test
  public void nonCanonicalLengthOfFilteredSubmessage() throws Exception {
    TestAllTypes payload =
        TestAllTypes.newBuilder().setOptionalInt32(1).setOptionalInt64(2).build();
    byte[] payloadBytes = payload.toByteArray();
    ByteArrayOutputStream data = new ByteArrayOutputStream();
    data.write(tag(NestedTestAllTypes.PAYLOAD_FIELD_NUMBER, 2));
    // Length padded to 5 bytes.
    data.write(payloadBytes.length | 0x80);
    data.write(0x80);
    data.write(0x80);
    data.write(0x80);
    data.write(0x00);
    data.write(payloadBytes);
    NestedTestAllTypes full = NestedTestAllTypes.parseFrom(data.toByteArray(), emptyRegistry());
    assertThat(full.getPayload()).isEqualTo(payload);
    FieldMask mask = mask("payload.optional_int64");
    assertMatches(
        NestedTestAllTypes.getDefaultInstance(), data.toByteArray(), mask, project(full, mask));
  }

  @Test
  public void nonCanonicalLengthOfNestedFilteredSubmessages() throws Exception {
    byte[] leaf = nested(42).toByteArray();
    // Unselected long string (> 128 B) forces canonical length to shrink across varint boundaries.
    StringBuilder padding = new StringBuilder();
    for (int i = 0; i < 200; i++) {
      padding.append('a');
    }
    byte[] payload =
        join(
            TestAllTypes.newBuilder()
                .setOptionalInt32(7)
                .setOptionalString(padding.toString())
                .build()
                .toByteArray(),
            overlongLengthDelimited(TestAllTypes.OPTIONAL_NESTED_MESSAGE_FIELD_NUMBER, leaf));
    byte[] level2 =
        join(
            overlongLengthDelimited(NestedTestAllTypes.PAYLOAD_FIELD_NUMBER, payload),
            overlongLengthDelimited(
                NestedTestAllTypes.EAGER_CHILD_FIELD_NUMBER,
                TestAllTypes.newBuilder().setOptionalInt64(99).build().toByteArray()));
    byte[] level1 = overlongLengthDelimited(NestedTestAllTypes.CHILD_FIELD_NUMBER, level2);
    byte[] root = overlongLengthDelimited(NestedTestAllTypes.CHILD_FIELD_NUMBER, level1);

    NestedTestAllTypes full = NestedTestAllTypes.parseFrom(root, emptyRegistry());
    assertThat(full.getChild().getChild().getPayload().getOptionalNestedMessage().getBb())
        .isEqualTo(42);
    String[] paths = {"child.child.payload.optional_nested_message.bb"};
    assertThat(parsesWholeMessage(NestedTestAllTypes.getDefaultInstance(), paths)).isFalse();
    FieldMask mask = mask(paths);
    assertMatches(NestedTestAllTypes.getDefaultInstance(), root, mask, project(full, mask));
  }

  private static byte[] overlongLengthDelimited(int fieldNumber, byte[] payload) {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    writeVarint(out, tag(fieldNumber, WireFormat.WIRETYPE_LENGTH_DELIMITED));
    // Encode length as a 5-byte overlong varint.
    int value = payload.length;
    for (int i = 0; i < 4; i++) {
      out.write((value & 0x7F) | 0x80);
      value >>>= 7;
    }
    out.write(value & 0x7F);
    out.write(payload, 0, payload.length);
    return out.toByteArray();
  }

  @Test
  public void wrongWireTypeForSelectedSubmessage_keptAsUnknownField() throws Exception {
    byte[] data = {
      (byte) tag(NestedTestAllTypes.PAYLOAD_FIELD_NUMBER, WireFormat.WIRETYPE_VARINT), 7
    };
    NestedTestAllTypes full = NestedTestAllTypes.parseFrom(data, emptyRegistry());
    assertMatches(
        NestedTestAllTypes.getDefaultInstance(), data, mask("payload.optional_int32"), full);
  }

  @Test
  public void malformedInput_throws() throws Exception {
    byte[] full = ALL_TYPES.toByteArray();
    byte[][] malformed = {
      Arrays.copyOf(full, full.length - 1), // Truncated.
      {0x0F}, // Invalid wire type.
      {0x0C}, // End-group tag without start-group tag.
      {0x00}, // Field number 0.
      {0x0A, (byte) 0xFF, (byte) 0xFF, (byte) 0xFF, (byte) 0xFF, 0x0F}, // Negative length.
      {0x08, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0}, // Malformed varint.
      nestedGroups(UnittestProto.TestAllTypes.OPTIONAL_INT32_FIELD_NUMBER + 1000, 101),
    };
    for (String[] paths :
        new String[][] {{"optional_int32"}, {"optional_nested_message.bb"}, {"oneof_uint32"}}) {
      FieldMaskParser<TestAllTypes> parser =
          FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask(paths));
      for (byte[] data : malformed) {
        assertThrows(InvalidProtocolBufferException.class, () -> parser.parse(data));
      }
    }
  }

  @Test
  public void malformedContentOfUnselectedSubmessage_notDetected() throws Exception {
    // optional_nested_message containing a truncated varint, then optional_int32 = 5.
    byte[] data =
        join(
            varints(tag(TestAllTypes.OPTIONAL_NESTED_MESSAGE_FIELD_NUMBER, 2)),
            new byte[] {1, (byte) 0x80, 0x08, 5});
    assertThrows(
        InvalidProtocolBufferException.class, () -> TestAllTypes.parseFrom(data, emptyRegistry()));
    assertThat(parse(TestAllTypes.getDefaultInstance(), data, "optional_int32"))
        .isEqualTo(TestAllTypes.newBuilder().setOptionalInt32(5).build());
  }

  @Test
  public void invalidPaths_throw() {
    for (String path :
        new String[] {
          "", "nonexistent", "optional_int32.foo", "optional_nested_message.nope", "."
        }) {
      FieldMask mask = mask(path);
      assertThrows(
          IllegalArgumentException.class,
          () -> FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask));
    }
  }

  @Test
  public void invalidSuffixAfterSelectedPrefix_stillThrows() {
    FieldMask prefixThenInvalid = mask("optional_nested_message", "optional_nested_message.nope");
    assertThrows(
        IllegalArgumentException.class,
        () -> FieldMaskParser.create(TestAllTypes.getDefaultInstance(), prefixThenInvalid));

    FieldMask prefixThenNonMessageSubpath = mask("optional_int32", "optional_int32.sub");
    assertThrows(
        IllegalArgumentException.class,
        () ->
            FieldMaskParser.create(TestAllTypes.getDefaultInstance(), prefixThenNonMessageSubpath));
  }

  @Test
  public void invalidSliceBounds_throwsIndexOutOfBounds() {
    FieldMaskParser<TestAllTypes> parser =
        FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask("optional_int32"));
    byte[] data = TestAllTypes.newBuilder().setOptionalInt32(1).build().toByteArray();
    ExtensionRegistryLite registry = emptyRegistry();
    assertThrows(IndexOutOfBoundsException.class, () -> parser.parse(data, -1, 1, registry));
    assertThrows(IndexOutOfBoundsException.class, () -> parser.parse(data, 0, -1, registry));
    assertThrows(
        IndexOutOfBoundsException.class, () -> parser.parse(data, data.length, 1, registry));
    assertThrows(
        IndexOutOfBoundsException.class, () -> parser.parse(data, 1, Integer.MAX_VALUE, registry));
  }

  @Test
  public void emptyWireInput_returnsDefaultInstance() throws Exception {
    for (String[] paths :
        new String[][] {{"optional_int32"}, {"optional_nested_message.bb"}, {"oneof_uint32"}}) {
      FieldMaskParser<TestAllTypes> parser =
          FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask(paths));
      assertThat(parser.parse(new byte[0])).isEqualTo(TestAllTypes.getDefaultInstance());
      assertThat(parser.parse(ByteString.EMPTY)).isEqualTo(TestAllTypes.getDefaultInstance());
    }
  }

  @Test
  public void partialOneofFallback_preservesExtensionsInsideSelectedFields() throws Exception {
    byte[] data = ALL_TYPES.toByteArray();
    FieldMask mask = mask("oneof_uint32", "optional_nested_message.bb");
    assertThat(parsesWholeMessage(TestAllTypes.getDefaultInstance(), "oneof_uint32")).isTrue();
    TestAllTypes expected = (TestAllTypes) project(ALL_TYPES, mask);
    assertThat(parseAllWays(TestAllTypes.getDefaultInstance(), data, mask, emptyRegistry()))
        .isEqualTo(expected);

    TestChildExtension extMsg =
        TestChildExtension.newBuilder()
            .setA("keep")
            .setB("drop")
            .setOptionalExtension(
                TestAllExtensions.newBuilder()
                    .setExtension(UnittestProto.optionalInt32Extension, 12))
            .build();
    // Combine TestAllTypes partial oneof + top-level scalar, or TestChildExtension via ByteString.
    FieldMaskParser<TestChildExtension> extParser =
        FieldMaskParser.create(
            TestChildExtension.getDefaultInstance(), mask("optional_extension", "a"));
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    UnittestProto.registerAllExtensions(registry);
    assertThat(extParser.parse(extMsg.toByteString(), registry))
        .isEqualTo(extMsg.toBuilder().clearB().build());
  }

  @Test
  public void fastPath_submessageWithOnlyUnselectedFields_preservesEmptySubmessageAndClearsOneof()
      throws Exception {
    TestAllTypes firstOneof = TestAllTypes.newBuilder().setOneofString("prior").build();
    TestAllTypes clearedWithUnselectedNestedFields =
        TestAllTypes.newBuilder()
            .setOneofNestedMessage(
                TestAllTypes.NestedMessage.newBuilder()
                    .setUnknownFields(
                        UnknownFieldSet.newBuilder()
                            .addField(999, UnknownFieldSet.Field.newBuilder().addVarint(1).build())
                            .build()))
            .build();
    byte[] combined = concat(firstOneof, clearedWithUnselectedNestedFields);
    FieldMask fullOneofMask =
        mask(
            "oneof_uint32",
            "oneof_nested_message.bb",
            "oneof_string",
            "oneof_bytes",
            "oneof_cord",
            "oneof_string_piece",
            "oneof_lazy_nested_message");
    assertThat(
            parsesWholeMessage(
                TestAllTypes.getDefaultInstance(),
                fullOneofMask.getPathsList().toArray(new String[0])))
        .isFalse();
    TestAllTypes full = TestAllTypes.parseFrom(combined, emptyRegistry());
    assertMatches(
        TestAllTypes.getDefaultInstance(), combined, fullOneofMask, project(full, fullOneofMask));
  }

  @Test
  public void recursionLimit_matchesGeneratedParserAt100And101() throws Exception {
    FieldMaskParser<TestAllTypes> parser =
        FieldMaskParser.create(TestAllTypes.getDefaultInstance(), mask("optional_int32"));
    byte[] groups = nestedGroups(TestAllTypes.OPTIONAL_INT32_FIELD_NUMBER + 1000, 100);
    byte[] tail = TestAllTypes.newBuilder().setOptionalInt32(99).build().toByteArray();
    byte[] depth100WithTail = new byte[groups.length + tail.length];
    System.arraycopy(groups, 0, depth100WithTail, 0, groups.length);
    System.arraycopy(tail, 0, depth100WithTail, groups.length, tail.length);
    assertThat(TestAllTypes.parseFrom(depth100WithTail, emptyRegistry()).getOptionalInt32())
        .isEqualTo(99);
    assertThat(parser.parse(depth100WithTail))
        .isEqualTo(TestAllTypes.newBuilder().setOptionalInt32(99).build());

    byte[] depth101 = nestedGroups(TestAllTypes.OPTIONAL_INT32_FIELD_NUMBER + 1000, 101);
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> TestAllTypes.parseFrom(depth101, emptyRegistry()));
    assertThrows(InvalidProtocolBufferException.class, () -> parser.parse(depth101));
  }

  @Test
  public void deepRecursiveMask_doesNotOverflowStack() throws Exception {
    StringBuilder pathBuilder = new StringBuilder();
    for (int i = 0; i < 4000; i++) {
      if (i > 0) {
        pathBuilder.append('.');
      }
      pathBuilder.append("child");
    }
    String fastPath = pathBuilder + ".payload.optional_int32";
    NestedTestAllTypes sample =
        NestedTestAllTypes.newBuilder()
            .setPayload(TestAllTypes.newBuilder().setOptionalInt32(7))
            .build();
    FieldMaskParser<NestedTestAllTypes> fastParser =
        FieldMaskParser.create(NestedTestAllTypes.getDefaultInstance(), mask(fastPath));
    assertThat(fastParser.parse(sample.toByteArray()))
        .isEqualTo(NestedTestAllTypes.getDefaultInstance());

    // Partial oneof deep mask must also compile and copy without overflowing the JVM stack.
    String fallbackPath = pathBuilder + ".payload.oneof_uint32";
    FieldMaskParser<NestedTestAllTypes> fallbackParser =
        FieldMaskParser.create(NestedTestAllTypes.getDefaultInstance(), mask(fallbackPath));
    assertThat(fallbackParser.parsesWholeMessage()).isTrue();
    NestedTestAllTypes nestedFive =
        NestedTestAllTypes.newBuilder()
            .setChild(
                NestedTestAllTypes.newBuilder()
                    .setPayload(TestAllTypes.newBuilder().setOneofString("drop")))
            .build();
    assertThat(fallbackParser.parse(nestedFive.toByteArray()))
        .isEqualTo(
            NestedTestAllTypes.newBuilder()
                .setChild(NestedTestAllTypes.getDefaultInstance())
                .build());
  }

  // Helpers.

  private static FieldMask mask(String... paths) {
    return FieldMask.newBuilder().addAllPaths(Arrays.asList(paths)).build();
  }

  private static ExtensionRegistryLite emptyRegistry() {
    return ExtensionRegistryLite.getEmptyRegistry();
  }

  @SuppressWarnings("unchecked") // The default instance of a T is a T.
  private static <T extends Message> T parse(T message, String... paths) throws IOException {
    return parse((T) message.getDefaultInstanceForType(), message.toByteArray(), paths);
  }

  private static <T extends Message> T parse(T prototype, byte[] data, String... paths)
      throws IOException {
    return parseAllWays(prototype, data, mask(paths), emptyRegistry());
  }

  /** Parses with every entry point, checks they agree, and returns the result. */
  private static <T extends Message> T parseAllWays(
      T prototype, byte[] data, FieldMask mask, ExtensionRegistryLite registry) throws IOException {
    FieldMaskParser<T> parser = FieldMaskParser.create(prototype, mask);
    T result = parser.parse(data, registry);
    byte[] padded = new byte[data.length + 7];
    System.arraycopy(data, 0, padded, 3, data.length);
    assertThat(parser.parse(padded, 3, data.length, registry)).isEqualTo(result);
    assertThat(parser.parse(ByteString.copyFrom(data), registry)).isEqualTo(result);
    assertThat(parser.parse(ByteString.copyFrom(padded).substring(3, 3 + data.length), registry))
        .isEqualTo(result);
    int half = data.length / 2;
    ByteString rope =
        ByteString.copyFrom(data, 0, half)
            .concat(ByteString.copyFrom(data, half, data.length - half));
    assertThat(parser.parse(rope, registry)).isEqualTo(result);
    return result;
  }

  private static <T extends Message> void assertMatches(
      T prototype, byte[] data, FieldMask mask, Message expected) throws IOException {
    T result = parseAllWays(prototype, data, mask, emptyRegistry());
    assertThat(result).isEqualTo(expected);
  }

  private static void assertMatchesReference(Message message, String... paths) throws IOException {
    FieldMask mask = mask(paths);
    assertMatches(
        message.getDefaultInstanceForType(), message.toByteArray(), mask, project(message, mask));
  }

  private static void assertMatchesFieldMaskUtil(Message message, String... paths)
      throws IOException {
    FieldMask mask = mask(paths);
    Message.Builder expected = message.newBuilderForType();
    FieldMaskUtil.merge(
        mask, message, expected, new FieldMaskUtil.MergeOptions().setReplacePrimitiveFields(true));
    assertMatches(
        message.getDefaultInstanceForType(), message.toByteArray(), mask, expected.buildPartial());
  }

  /**
   * Reference semantics: keeps only the selected fields of a fully parsed message. Sub-paths of
   * repeated fields apply to every element.
   */
  private static Message project(Message message, FieldMask mask) {
    Map<String, Object> tree = new LinkedHashMap<>();
    for (String path : mask.getPathsList()) {
      Map<String, Object> node = tree;
      String[] parts = path.split("\\.", -1);
      for (int i = 0; i < parts.length && node != null; i++) {
        if (i == parts.length - 1) {
          node.put(parts[i], null);
        } else if (!node.containsKey(parts[i])) {
          Map<String, Object> child = new LinkedHashMap<>();
          node.put(parts[i], child);
          node = child;
        } else {
          node = asTree(node.get(parts[i]));
        }
      }
    }
    return project(message, tree);
  }

  private static Message project(Message message, Map<String, Object> tree) {
    Message.Builder builder = message.newBuilderForType();
    for (Map.Entry<FieldDescriptor, Object> entry : message.getAllFields().entrySet()) {
      FieldDescriptor field = entry.getKey();
      if (field.isExtension() || !tree.containsKey(field.getName())) {
        continue;
      }
      Map<String, Object> subtree = asTree(tree.get(field.getName()));
      if (subtree == null) {
        builder.setField(field, entry.getValue());
        continue;
      }
      if (field.isRepeated()) {
        for (Object element : (List<?>) entry.getValue()) {
          builder.addRepeatedField(field, project((Message) element, subtree));
        }
      } else {
        builder.setField(field, project((Message) entry.getValue(), subtree));
      }
    }
    return builder.buildPartial();
  }

  @SuppressWarnings("unchecked") // Inner nodes of the path tree are always maps.
  private static Map<String, Object> asTree(Object node) {
    return (Map<String, Object>) node;
  }

  private static TestAllTypes.NestedMessage nested(int bb) {
    return TestAllTypes.NestedMessage.newBuilder().setBb(bb).build();
  }

  private static byte[] concat(Message... messages) {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    for (Message message : messages) {
      byte[] bytes = message.toByteArray();
      out.write(bytes, 0, bytes.length);
    }
    return out.toByteArray();
  }

  private static byte[] nestedGroups(int fieldNumber, int depth) {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    for (int i = 0; i < depth; i++) {
      writeVarint(out, tag(fieldNumber, WireFormat.WIRETYPE_START_GROUP));
    }
    for (int i = 0; i < depth; i++) {
      writeVarint(out, tag(fieldNumber, WireFormat.WIRETYPE_END_GROUP));
    }
    return out.toByteArray();
  }

  /** {@code message Wide { TestAllTypes f100 = 100; ... TestAllTypes f169 = 169; }} */
  private static final Descriptor WIDE = buildWideDescriptor();

  private static Descriptor buildWideDescriptor() {
    String allTypes = "." + TestAllTypes.getDescriptor().getFullName();
    DescriptorProto.Builder wide = DescriptorProto.newBuilder().setName("Wide");
    for (int number = 100; number < 170; number++) {
      wide.addField(field("f" + number, number, FieldDescriptorProto.Type.TYPE_MESSAGE, allTypes));
    }
    FileDescriptorProto file =
        FileDescriptorProto.newBuilder()
            .setName("fmp_wide.proto")
            .setPackage("fmp_test")
            .addDependency(UnittestProto.getDescriptor().getName())
            .addMessageType(wide)
            .build();
    try {
      return FileDescriptor.buildFrom(file, new FileDescriptor[] {UnittestProto.getDescriptor()})
          .findMessageTypeByName("Wide");
    } catch (DescriptorValidationException e) {
      throw new LinkageError("Invalid test descriptor", e);
    }
  }

  /** {@code syntax = "proto3"; message Proto3Optional { optional int32 x = 1; int32 y = 2; }} */
  private static final Descriptor PROTO3_OPTIONAL = buildProto3OptionalDescriptor();

  private static Descriptor buildProto3OptionalDescriptor() {
    FileDescriptorProto file =
        FileDescriptorProto.newBuilder()
            .setName("fmp_proto3_optional.proto")
            .setPackage("fmp_test")
            .setSyntax("proto3")
            .addMessageType(
                DescriptorProto.newBuilder()
                    .setName("Proto3Optional")
                    .addField(
                        field("x", 1, FieldDescriptorProto.Type.TYPE_INT32, null)
                            .setProto3Optional(true)
                            .setOneofIndex(0))
                    .addField(field("y", 2, FieldDescriptorProto.Type.TYPE_INT32, null))
                    .addOneofDecl(OneofDescriptorProto.newBuilder().setName("_x")))
            .build();
    try {
      return FileDescriptor.buildFrom(file, new FileDescriptor[0])
          .findMessageTypeByName("Proto3Optional");
    } catch (DescriptorValidationException e) {
      throw new LinkageError("Invalid test descriptor", e);
    }
  }

  private static boolean parsesWholeMessage(Message prototype, String... paths) {
    return FieldMaskParser.create(prototype, mask(paths)).parsesWholeMessage();
  }

  private static FieldDescriptorProto.Builder field(
      String name, int number, FieldDescriptorProto.Type type, String typeName) {
    FieldDescriptorProto.Builder field =
        FieldDescriptorProto.newBuilder()
            .setName(name)
            .setNumber(number)
            .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
            .setType(type);
    return typeName == null ? field : field.setTypeName(typeName);
  }

  private static byte[] lengthDelimited(int fieldNumber, Message message) {
    return lengthDelimited(fieldNumber, message.toByteArray());
  }

  private static byte[] lengthDelimited(int fieldNumber, byte[] payload) {
    return join(
        varints(tag(fieldNumber, WireFormat.WIRETYPE_LENGTH_DELIMITED), payload.length), payload);
  }

  private static int tag(int fieldNumber, int wireType) {
    return (fieldNumber << 3) | wireType;
  }

  private static byte[] varints(int... values) {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    for (int value : values) {
      writeVarint(out, value);
    }
    return out.toByteArray();
  }

  private static byte[] join(byte[]... arrays) {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    for (byte[] array : arrays) {
      out.write(array, 0, array.length);
    }
    return out.toByteArray();
  }

  private static void writeVarint(ByteArrayOutputStream out, int value) {
    while ((value & ~0x7F) != 0) {
      out.write((value & 0x7F) | 0x80);
      value >>>= 7;
    }
    out.write(value);
  }

  /** Sets every field (two elements for repeated fields) to distinct values, two levels deep. */
  private static Message fill(Message.Builder builder) {
    return fill(builder, new int[] {1}, 0);
  }

  private static Message fill(Message.Builder builder, int[] counter, int depth) {
    for (FieldDescriptor field : builder.getDescriptorForType().getFields()) {
      int count = field.isRepeated() ? 2 : 1;
      for (int i = 0; i < count; i++) {
        Object value = value(builder, field, counter, depth);
        if (value == null) {
          break;
        }
        if (field.isRepeated()) {
          builder.addRepeatedField(field, value);
        } else {
          builder.setField(field, value);
        }
      }
    }
    return builder.buildPartial();
  }

  // Switch expressions were released in Java 14, and protobuf supports Java 8.
  @SuppressWarnings("StatementSwitchToExpressionSwitch")
  private static Object value(
      Message.Builder builder, FieldDescriptor field, int[] counter, int depth) {
    int n = counter[0]++;
    switch (field.getJavaType()) {
      case INT:
        return n % 3 == 0 ? -n : n * 1000;
      case LONG:
        return n % 3 == 0 ? -(long) n : (long) n << 40;
      case FLOAT:
        return n + 0.5f;
      case DOUBLE:
        return n + 0.25;
      case BOOLEAN:
        return n % 2 == 0;
      case STRING:
        return "s" + n + "\u00e9";
      case BYTE_STRING:
        return ByteString.copyFromUtf8("b" + n);
      case ENUM:
        List<EnumValueDescriptor> values = field.getEnumType().getValues();
        return values.get(n % values.size());
      case MESSAGE:
        // Map entries do not count as a level.
        boolean mapEntry = field.getMessageType().getOptions().getMapEntry();
        if (depth >= 2 && !mapEntry) {
          return null;
        }
        return fill(builder.newBuilderForField(field), counter, mapEntry ? depth : depth + 1);
    }
    throw new AssertionError(field);
  }
}
