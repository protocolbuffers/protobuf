// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static org.junit.Assert.assertThrows;

import com.google.protobuf.UnittestLite.OptionalGroup_extension_lite;
import com.google.protobuf.UnittestLite.RecursiveMessage;
import com.google.protobuf.UnittestLite.TestAllExtensionsLite;
import com.google.protobuf.UnittestLite.TestAllTypesLite;
import com.google.protobuf.UnittestLite.TestAllTypesLite.NestedMessage;
import com.google.protobuf.UnittestLite.TestAllTypesLite.NestedMessage2;
import com.google.protobuf.UnittestLite.TestAllTypesLite.OptionalGroup;
import com.google.protobuf.UnittestLite.TestAllTypesLite.RepeatedGroup;
import com.google.protobuf.UnittestLite.TestMergeExceptionLite;
import com.google.protobuf.UnittestLite.TestMessageSetLite;
import com.google.protobuf.UnittestLite.V1MessageLite;
import com.google.protobuf.testing.Proto3TestingLite.Proto3MessageLite;
import com.google.protobuf.testing.Proto3TestingLite.Proto3MessageLiteWithMaps;
import proto2_unittest.UnittestProto.TestOneof;
import java.util.List;
import java.util.Map;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/**
 * Unit tests for parse-time finalization in {@link MessageSchema#parseFresh}, covering single-list,
 * multi-list, singular/oneof submessage merges, maps, groups, extensions, unknown fields, error
 * paths, and {@link Schema#mergeFrom} mutability preservation.
 */
@RunWith(JUnit4.class)
public class MessageSchemaParseFreshFinalizationTest {

  private static final ExtensionRegistryLite EMPTY_REGISTRY =
      ExtensionRegistryLite.getEmptyRegistry();

  @Test
  public void scalarOnlyMessage_finalizedImmutable() throws Exception {
    Proto3MessageLite zeroLists =
        Proto3MessageLite.parseFrom(
            Proto3MessageLite.newBuilder().setFieldInt325(12).build().toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(zeroLists)).isFalse();
    assertThat(zeroLists.getFieldInt325()).isEqualTo(12);
  }

  @Test
  public void singleRepeatedScalarList_finalizedImmutable() throws Exception {
    Proto3MessageLite oneList =
        Proto3MessageLite.parseFrom(
            Proto3MessageLite.newBuilder()
                .addFieldStringList26("a")
                .addFieldStringList26("b")
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(oneList)).isFalse();
    List<String> singleList = oneList.getFieldStringList26List();
    assertThat(singleList).containsExactly("a", "b").inOrder();
    assertThrows(UnsupportedOperationException.class, () -> singleList.add("c"));
  }

  @Test
  public void singleRepeatedMessageList_finalizedImmutable() throws Exception {
    Proto3MessageLite oneMsgList =
        Proto3MessageLite.parseFrom(
            Proto3MessageLite.newBuilder()
                .addFieldMessageList27(Proto3MessageLite.newBuilder().setFieldInt325(99).build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(oneMsgList)).isFalse();
    List<Proto3MessageLite> singleMsgList = oneMsgList.getFieldMessageList27List();
    assertThat(singleMsgList).hasSize(1);
    assertThat(singleMsgList.get(0).getFieldInt325()).isEqualTo(99);
    assertThat(isMutable(singleMsgList.get(0))).isFalse();
    assertThrows(UnsupportedOperationException.class, () -> singleMsgList.clear());
  }

  @Test
  public void nonContiguousSameRepeatedList_finalizedImmutable() throws Exception {
    byte[] listPart1 =
        Proto3MessageLite.newBuilder().addFieldStringList26("first").build().toByteArray();
    byte[] scalarMid = Proto3MessageLite.newBuilder().setFieldInt325(42).build().toByteArray();
    byte[] listPart2 =
        Proto3MessageLite.newBuilder().addFieldStringList26("second").build().toByteArray();
    Proto3MessageLite nonContiguous =
        Proto3MessageLite.parseFrom(
            concat(concat(listPart1, scalarMid), listPart2), EMPTY_REGISTRY);
    assertThat(isMutable(nonContiguous)).isFalse();
    assertThat(nonContiguous.getFieldInt325()).isEqualTo(42);
    List<String> nonContigList = nonContiguous.getFieldStringList26List();
    assertThat(nonContigList).containsExactly("first", "second").inOrder();
    assertThrows(UnsupportedOperationException.class, () -> nonContigList.add("third"));
  }

  @Test
  public void mismatchedWireTypeRepeatedField_emptyListFinalizedImmutable() throws Exception {
    // parseRepeatedField creates a mutable empty list before rejecting the wire type; the list
    // must still be finalized immutable.
    ByteString.Output badWireOut = ByteString.newOutput();
    CodedOutputStream badWireCos = CodedOutputStream.newInstance(badWireOut);
    badWireCos.writeFixed64(26, 0x12345678L); // field 26 is repeated string (length-delimited)
    badWireCos.flush();
    Proto3MessageLite mismatchedWire =
        Proto3MessageLite.parseFrom(badWireOut.toByteString().toByteArray(), EMPTY_REGISTRY);
    assertThat(isMutable(mismatchedWire)).isFalse();
    List<String> emptyMismatchedList = mismatchedWire.getFieldStringList26List();
    assertThat(emptyMismatchedList).isEmpty();
    assertThrows(UnsupportedOperationException.class, () -> emptyMismatchedList.add("x"));
  }

  @Test
  public void multipleDistinctRepeatedLists_allFinalizedImmutable() throws Exception {
    Proto3MessageLite twoLists =
        Proto3MessageLite.parseFrom(
            Proto3MessageLite.newBuilder()
                .addFieldStringList26("x")
                .addFieldInt32List22(7)
                .addFieldMessageList27(Proto3MessageLite.newBuilder().setFieldInt325(3).build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(twoLists)).isFalse();
    List<String> strList = twoLists.getFieldStringList26List();
    List<Integer> intList = twoLists.getFieldInt32List22List();
    List<Proto3MessageLite> msgList = twoLists.getFieldMessageList27List();
    assertThrows(UnsupportedOperationException.class, () -> strList.add("y"));
    assertThrows(UnsupportedOperationException.class, () -> intList.add(8));
    assertThrows(UnsupportedOperationException.class, () -> msgList.clear());
    assertThat(isMutable(msgList.get(0))).isFalse();
  }

  @Test
  public void interleavedRepeatedLists_fallbackFinalizesAllImmutable() throws Exception {
    byte[] a1 = Proto3MessageLite.newBuilder().addFieldStringList26("a1").build().toByteArray();
    byte[] b1 = Proto3MessageLite.newBuilder().addFieldInt32List22(1).build().toByteArray();
    byte[] a2 = Proto3MessageLite.newBuilder().addFieldStringList26("a2").build().toByteArray();
    byte[] b2 = Proto3MessageLite.newBuilder().addFieldInt32List22(2).build().toByteArray();
    byte[] a3 = Proto3MessageLite.newBuilder().addFieldStringList26("a3").build().toByteArray();
    Proto3MessageLite interleaved =
        Proto3MessageLite.parseFrom(
            concat(concat(concat(concat(a1, b1), a2), b2), a3), EMPTY_REGISTRY);
    assertThat(isMutable(interleaved)).isFalse();
    List<String> interStr = interleaved.getFieldStringList26List();
    List<Integer> interInt = interleaved.getFieldInt32List22List();
    assertThat(interStr).containsExactly("a1", "a2", "a3").inOrder();
    assertThat(interInt).containsExactly(1, 2).inOrder();
    assertThrows(UnsupportedOperationException.class, () -> interStr.add("a4"));
    assertThrows(UnsupportedOperationException.class, () -> interInt.add(3));
  }

  @Test
  public void emptyPackedRepeatedFieldTransition_allFinalizedImmutable() throws Exception {
    // Packed 0-byte repeated field followed by another list and revisited ([emptyPackedA, listB,
    // listA]).
    ByteString.Output emptyPackedOut = ByteString.newOutput();
    CodedOutputStream emptyPackedCos = CodedOutputStream.newInstance(emptyPackedOut);
    emptyPackedCos.writeTag(22, WireFormat.WIRETYPE_LENGTH_DELIMITED);
    emptyPackedCos.writeUInt32NoTag(0);
    emptyPackedCos.flush();
    byte[] emptyPackedA = emptyPackedOut.toByteString().toByteArray();
    byte[] a1 = Proto3MessageLite.newBuilder().addFieldStringList26("a1").build().toByteArray();
    byte[] b1 = Proto3MessageLite.newBuilder().addFieldInt32List22(1).build().toByteArray();
    Proto3MessageLite packedTransition =
        Proto3MessageLite.parseFrom(concat(concat(emptyPackedA, a1), b1), EMPTY_REGISTRY);
    assertThat(isMutable(packedTransition)).isFalse();
    List<String> packedStrList = packedTransition.getFieldStringList26List();
    List<Integer> packedIntList = packedTransition.getFieldInt32List22List();
    assertThat(packedStrList).containsExactly("a1");
    assertThat(packedIntList).containsExactly(1);
    assertThrows(UnsupportedOperationException.class, () -> packedStrList.add("z"));
    assertThrows(UnsupportedOperationException.class, () -> packedIntList.add(9));
  }

  @Test
  public void duplicateProto3SingularMessage_mergesAndFinalizesImmutable() throws Exception {
    byte[] p3a =
        Proto3MessageLite.newBuilder()
            .setFieldMessage10(Proto3MessageLite.newBuilder().setFieldInt325(11).build())
            .build()
            .toByteArray();
    byte[] p3b =
        Proto3MessageLite.newBuilder()
            .setFieldMessage10(Proto3MessageLite.newBuilder().setFieldString9("merged").build())
            .build()
            .toByteArray();
    Proto3MessageLite p3Merged = Proto3MessageLite.parseFrom(concat(p3a, p3b), EMPTY_REGISTRY);
    assertThat(isMutable(p3Merged)).isFalse();
    assertThat(isMutable(p3Merged.getFieldMessage10())).isFalse();
    assertThat(p3Merged.getFieldMessage10().getFieldInt325()).isEqualTo(11);
    assertThat(p3Merged.getFieldMessage10().getFieldString9()).isEqualTo("merged");
  }

  @Test
  public void duplicateSingularMessageWithListAndUnknowns_mergesAndFinalizesImmutable()
      throws Exception {
    ByteString.Output subWithUnknownOut = ByteString.newOutput();
    CodedOutputStream subWithUnknownCos = CodedOutputStream.newInstance(subWithUnknownOut);
    subWithUnknownCos.writeString(26, "sub1");
    subWithUnknownCos.writeInt32(888, 777);
    subWithUnknownCos.flush();
    ByteString.Output parentPart1Out = ByteString.newOutput();
    CodedOutputStream parentPart1Cos = CodedOutputStream.newInstance(parentPart1Out);
    parentPart1Cos.writeBytes(10, subWithUnknownOut.toByteString());
    parentPart1Cos.flush();
    byte[] parentPart2 =
        Proto3MessageLite.newBuilder()
            .setFieldMessage10(Proto3MessageLite.newBuilder().addFieldStringList26("sub2").build())
            .build()
            .toByteArray();
    Proto3MessageLite mergedSubWithList =
        Proto3MessageLite.parseFrom(
            concat(parentPart1Out.toByteString().toByteArray(), parentPart2), EMPTY_REGISTRY);
    assertThat(isMutable(mergedSubWithList)).isFalse();
    Proto3MessageLite childMerged = mergedSubWithList.getFieldMessage10();
    assertThat(isMutable(childMerged)).isFalse();
    List<String> childMergedList = childMerged.getFieldStringList26List();
    assertThat(childMergedList).containsExactly("sub1", "sub2").inOrder();
    assertThrows(UnsupportedOperationException.class, () -> childMergedList.add("x"));
    UnknownFieldSetLite childUnknownFields = childMerged.unknownFields;
    assertThrows(UnsupportedOperationException.class, childUnknownFields::checkMutable);
  }

  @Test
  public void duplicateProto2SingularMessage_flushesPresenceBitsAndMergesImmutable()
      throws Exception {
    byte[] p2a =
        TestAllTypesLite.newBuilder()
            .setOptionalInt32(5)
            .setOptionalNestedMessage(NestedMessage.newBuilder().setBb(10).build())
            .build()
            .toByteArray();
    byte[] p2b =
        TestAllTypesLite.newBuilder()
            .setOptionalNestedMessage(NestedMessage.newBuilder().setCc(20L).build())
            .build()
            .toByteArray();
    TestAllTypesLite p2Merged = TestAllTypesLite.parseFrom(concat(p2a, p2b), EMPTY_REGISTRY);
    assertThat(isMutable(p2Merged)).isFalse();
    assertThat(isMutable(p2Merged.getOptionalNestedMessage())).isFalse();
    assertThat(p2Merged.hasOptionalInt32()).isTrue();
    assertThat(p2Merged.getOptionalInt32()).isEqualTo(5);
    assertThat(p2Merged.getOptionalNestedMessage().getBb()).isEqualTo(10);
    assertThat(p2Merged.getOptionalNestedMessage().getCc()).isEqualTo(20L);
  }

  @Test
  public void emptySingularMessage_presentAndFinalizedImmutable() throws Exception {
    TestAllTypesLite emptySub =
        TestAllTypesLite.parseFrom(
            TestAllTypesLite.newBuilder()
                .setOptionalNestedMessage(NestedMessage.getDefaultInstance())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(emptySub)).isFalse();
    assertThat(emptySub.hasOptionalNestedMessage()).isTrue();
    assertThat(isMutable(emptySub.getOptionalNestedMessage())).isFalse();
  }

  @Test
  public void duplicateOneofMessage_mergesAndFinalizesImmutable() throws Exception {
    byte[] part1 =
        Proto3MessageLite.newBuilder()
            .setFieldMessage62(Proto3MessageLite.newBuilder().setFieldInt325(1).build())
            .build()
            .toByteArray();
    byte[] part2 =
        Proto3MessageLite.newBuilder()
            .setFieldMessage62(Proto3MessageLite.newBuilder().setFieldString9("two").build())
            .build()
            .toByteArray();
    Proto3MessageLite merged = Proto3MessageLite.parseFrom(concat(part1, part2), EMPTY_REGISTRY);
    assertThat(isMutable(merged)).isFalse();
    assertThat(isMutable(merged.getFieldMessage62())).isFalse();
    assertThat(merged.getFieldMessage62().getFieldInt325()).isEqualTo(1);
    assertThat(merged.getFieldMessage62().getFieldString9()).isEqualTo("two");
  }

  @Test
  public void oneofMessageSwitchedViaScalar_replacesAndFinalizesImmutable() throws Exception {
    byte[] part1 =
        Proto3MessageLite.newBuilder()
            .setFieldMessage62(Proto3MessageLite.newBuilder().setFieldInt325(1).build())
            .build()
            .toByteArray();
    byte[] scalar = Proto3MessageLite.newBuilder().setFieldString61("mid").build().toByteArray();
    byte[] part2 =
        Proto3MessageLite.newBuilder()
            .setFieldMessage62(Proto3MessageLite.newBuilder().setFieldString9("two").build())
            .build()
            .toByteArray();
    Proto3MessageLite switched =
        Proto3MessageLite.parseFrom(concat(concat(part1, scalar), part2), EMPTY_REGISTRY);
    assertThat(isMutable(switched)).isFalse();
    assertThat(isMutable(switched.getFieldMessage62())).isFalse();
    assertThat(switched.getFieldMessage62().getFieldInt325()).isEqualTo(0);
    assertThat(switched.getFieldMessage62().getFieldString9()).isEqualTo("two");
  }

  @Test
  public void oneofMessageSwitchedToDifferentMessageField_replacesAndFinalizesImmutable()
      throws Exception {
    byte[] msgA =
        TestAllTypesLite.newBuilder()
            .setOneofNestedMessage(NestedMessage.newBuilder().setBb(7).build())
            .build()
            .toByteArray();
    byte[] msgB =
        TestAllTypesLite.newBuilder()
            .setOneofNestedMessage2(NestedMessage2.newBuilder().setDd(8).build())
            .build()
            .toByteArray();
    TestAllTypesLite msgSwitch = TestAllTypesLite.parseFrom(concat(msgA, msgB), EMPTY_REGISTRY);
    assertThat(isMutable(msgSwitch)).isFalse();
    assertThat(msgSwitch.getOneofFieldCase())
        .isEqualTo(TestAllTypesLite.OneofFieldCase.ONEOF_NESTED_MESSAGE2);
    assertThat(isMutable(msgSwitch.getOneofNestedMessage2())).isFalse();
    assertThat(msgSwitch.getOneofNestedMessage2().getDd()).isEqualTo(8);
  }

  @Test
  public void oneofGroup_finalizedImmutable() throws Exception {
    TestOneof withOneofGroup =
        TestOneof.parseFrom(
            TestOneof.newBuilder()
                .setFooGroup(TestOneof.FooGroup.newBuilder().setA(70).setB("grp").build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(withOneofGroup)).isFalse();
    assertThat(isMutable(withOneofGroup.getFooGroup())).isFalse();
    assertThat(withOneofGroup.getFooGroup().getA()).isEqualTo(70);
    assertThat(withOneofGroup.getFooGroup().getB()).isEqualTo("grp");
  }

  @Test
  public void optionalGroup_finalizedImmutable() throws Exception {
    TestAllTypesLite withGroup =
        TestAllTypesLite.parseFrom(
            TestAllTypesLite.newBuilder()
                .setOptionalGroup(OptionalGroup.newBuilder().setA(42).build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(withGroup)).isFalse();
    assertThat(isMutable(withGroup.getOptionalGroup())).isFalse();
    assertThat(withGroup.getOptionalGroup().getA()).isEqualTo(42);
  }

  @Test
  public void repeatedGroup_finalizedImmutable() throws Exception {
    TestAllTypesLite withRepeatedGroup =
        TestAllTypesLite.parseFrom(
            TestAllTypesLite.newBuilder()
                .addRepeatedGroup(RepeatedGroup.newBuilder().setA(1).build())
                .addRepeatedGroup(RepeatedGroup.newBuilder().setA(2).build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(withRepeatedGroup)).isFalse();
    List<RepeatedGroup> repGroups = withRepeatedGroup.getRepeatedGroupList();
    assertThat(repGroups).hasSize(2);
    assertThat(isMutable(repGroups.get(0))).isFalse();
    assertThat(isMutable(repGroups.get(1))).isFalse();
    assertThrows(UnsupportedOperationException.class, () -> repGroups.clear());
  }

  @Test
  public void mapFields_finalizedImmutable() throws Exception {
    Proto3MessageLiteWithMaps withMap =
        Proto3MessageLiteWithMaps.parseFrom(
            Proto3MessageLiteWithMaps.newBuilder()
                .putFieldMapBoolBool1(true, false)
                .putFieldMapStringMessage163(
                    "k", Proto3MessageLite.newBuilder().setFieldInt325(55).build())
                .build()
                .toByteArray(),
            EMPTY_REGISTRY);
    assertThat(isMutable(withMap)).isFalse();
    Map<Boolean, Boolean> map = withMap.getFieldMapBoolBool1Map();
    assertThrows(UnsupportedOperationException.class, () -> map.put(false, true));
    Map<String, Proto3MessageLite> msgMap = withMap.getFieldMapStringMessage163Map();
    Proto3MessageLite defaultMsg = Proto3MessageLite.getDefaultInstance();
    assertThrows(UnsupportedOperationException.class, () -> msgMap.put("k2", defaultMsg));
    assertThat(isMutable(msgMap.get("k"))).isFalse();
    assertThat(msgMap.get("k").getFieldInt325()).isEqualTo(55);
  }

  @Test
  public void extensions_finalizedImmutable() throws Exception {
    ExtensionRegistryLite registry = TestUtilLite.getExtensionRegistryLite();
    TestAllExtensionsLite withExt =
        TestAllExtensionsLite.parseFrom(
            TestAllExtensionsLite.newBuilder()
                .setExtension(
                    UnittestLite.optionalNestedMessageExtensionLite,
                    NestedMessage.newBuilder().setBb(77).build())
                .addExtension(
                    UnittestLite.repeatedNestedMessageExtensionLite,
                    NestedMessage.newBuilder().setBb(88).build())
                .build()
                .toByteArray(),
            registry);
    assertThat(isMutable(withExt)).isFalse();
    assertThat(withExt.extensions.isImmutable()).isTrue();
    assertThat(isMutable(withExt.getExtension(UnittestLite.optionalNestedMessageExtensionLite)))
        .isFalse();
    List<NestedMessage> repExtMsgs =
        withExt.getExtension(UnittestLite.repeatedNestedMessageExtensionLite);
    assertThat(repExtMsgs).hasSize(1);
    assertThat(isMutable(repExtMsgs.get(0))).isFalse();
    assertThat(repExtMsgs.get(0).getBb()).isEqualTo(88);
  }

  @Test
  public void messageSet_finalizedImmutable() throws Exception {
    ExtensionRegistryLite registry = TestUtilLite.getExtensionRegistryLite();
    TestMessageSetLite msgSet =
        TestMessageSetLite.parseFrom(
            TestMessageSetLite.getDefaultInstance().toByteArray(), registry);
    assertThat(isMutable(msgSet)).isFalse();
    assertThat(msgSet.extensions.isImmutable()).isTrue();
  }

  @Test
  public void duplicateExtendableSubmessage_mergesExtensionsAndFinalizesImmutable()
      throws Exception {
    ExtensionRegistryLite registry = TestUtilLite.getExtensionRegistryLite();
    byte[] extPart1 =
        TestMergeExceptionLite.newBuilder()
            .setAllExtensions(
                TestAllExtensionsLite.newBuilder()
                    .setExtension(
                        UnittestLite.optionalNestedMessageExtensionLite,
                        NestedMessage.newBuilder().setBb(11).build())
                    .setExtension(
                        UnittestLite.optionalGroupExtensionLite,
                        OptionalGroup_extension_lite.newBuilder().setA(33).build())
                    .build())
            .build()
            .toByteArray();
    byte[] extPart2 =
        TestMergeExceptionLite.newBuilder()
            .setAllExtensions(
                TestAllExtensionsLite.newBuilder()
                    .setExtension(
                        UnittestLite.optionalNestedMessageExtensionLite,
                        NestedMessage.newBuilder().setCc(22L).build())
                    .setExtension(
                        UnittestLite.optionalGroupExtensionLite,
                        OptionalGroup_extension_lite.newBuilder().setA(44).build())
                    .build())
            .build()
            .toByteArray();
    TestMergeExceptionLite extMerged =
        TestMergeExceptionLite.parseFrom(concat(extPart1, extPart2), registry);
    assertThat(isMutable(extMerged)).isFalse();
    assertThat(isMutable(extMerged.getAllExtensions())).isFalse();
    NestedMessage mergedExtMsg =
        extMerged.getAllExtensions().getExtension(UnittestLite.optionalNestedMessageExtensionLite);
    assertThat(isMutable(mergedExtMsg)).isFalse();
    assertThat(mergedExtMsg.getBb()).isEqualTo(11);
    assertThat(mergedExtMsg.getCc()).isEqualTo(22L);
    OptionalGroup_extension_lite mergedExtGroup =
        extMerged.getAllExtensions().getExtension(UnittestLite.optionalGroupExtensionLite);
    assertThat(isMutable(mergedExtGroup)).isFalse();
    assertThat(mergedExtGroup.getA()).isEqualTo(44);
  }

  @Test
  public void builderMergeFromExistingImmutableExtension_mergesAndFinalizesImmutable()
      throws Exception {
    ExtensionRegistryLite registry = TestUtilLite.getExtensionRegistryLite();
    TestAllExtensionsLite existingExt =
        TestAllExtensionsLite.parseFrom(
            TestAllExtensionsLite.newBuilder()
                .setExtension(
                    UnittestLite.optionalNestedMessageExtensionLite,
                    NestedMessage.newBuilder().setBb(5).build())
                .build()
                .toByteArray(),
            registry);
    byte[] extUpdate =
        TestAllExtensionsLite.newBuilder()
            .setExtension(
                UnittestLite.optionalNestedMessageExtensionLite,
                NestedMessage.newBuilder().setCc(6L).build())
            .build()
            .toByteArray();
    TestAllExtensionsLite builderMergedExt =
        existingExt.toBuilder().mergeFrom(extUpdate, registry).build();
    NestedMessage builderExtMsg =
        builderMergedExt.getExtension(UnittestLite.optionalNestedMessageExtensionLite);
    assertThat(builderExtMsg.getBb()).isEqualTo(5);
    assertThat(builderExtMsg.getCc()).isEqualTo(6L);
    assertThat(isMutable(builderExtMsg)).isFalse();
  }

  @Test
  public void extendableMessageWithUnknownFields_finalizedImmutable() throws Exception {
    ExtensionRegistryLite registry = TestUtilLite.getExtensionRegistryLite();
    ByteString.Output extUnknownOut = ByteString.newOutput();
    CodedOutputStream extUnknownCos = CodedOutputStream.newInstance(extUnknownOut);
    extUnknownCos.writeInt32(9999, 54321);
    extUnknownCos.flush();
    TestAllExtensionsLite extWithUnknown =
        TestAllExtensionsLite.parseFrom(extUnknownOut.toByteString().toByteArray(), registry);
    assertThat(isMutable(extWithUnknown)).isFalse();
    assertThat(extWithUnknown.extensions.isImmutable()).isTrue();
    UnknownFieldSetLite extUnknownFields = extWithUnknown.unknownFields;
    assertThrows(UnsupportedOperationException.class, extUnknownFields::checkMutable);
  }

  @Test
  public void unknownFields_finalizedImmutable() throws Exception {
    ByteString.Output out = ByteString.newOutput();
    CodedOutputStream cos = CodedOutputStream.newInstance(out);
    cos.writeInt32(999, 12345);
    cos.flush();
    Proto3MessageLite withUnknown =
        Proto3MessageLite.parseFrom(out.toByteString().toByteArray(), EMPTY_REGISTRY);
    assertThat(isMutable(withUnknown)).isFalse();
    UnknownFieldSetLite unknownFields = withUnknown.unknownFields;
    assertThrows(UnsupportedOperationException.class, unknownFields::checkMutable);
  }

  @Test
  public void schemaMergeFrom_leavesTargetAndChildrenMutable() throws Exception {
    byte[] wire =
        Proto3MessageLite.newBuilder()
            .setFieldInt325(9)
            .setFieldMessage10(Proto3MessageLite.newBuilder().setFieldString9("child").build())
            .addFieldStringList26("item")
            .build()
            .toByteArray();

    Schema<Proto3MessageLite> schema = Protobuf.getInstance().schemaFor(Proto3MessageLite.class);
    Proto3MessageLite target = schema.newInstance();
    schema.mergeFrom(target, wire, 0, wire.length, new ArrayDecoders.Registers());
    assertThat(isMutable(target)).isTrue();
    assertThat(isMutable(target.getFieldMessage10())).isTrue();
    assertThat(((Internal.ProtobufList<?>) target.getFieldStringList26List()).isModifiable())
        .isTrue();
  }

  @Test
  public void builderMergeFrom_remainsMutableUntilBuild() throws Exception {
    byte[] wire =
        Proto3MessageLite.newBuilder()
            .setFieldInt325(9)
            .setFieldMessage10(Proto3MessageLite.newBuilder().setFieldString9("child").build())
            .addFieldStringList26("item")
            .build()
            .toByteArray();

    Proto3MessageLite.Builder builder =
        Proto3MessageLite.newBuilder().mergeFrom(wire, EMPTY_REGISTRY);
    builder.setFieldInt325(10);
    Proto3MessageLite built = builder.build();
    assertThat(built.getFieldInt325()).isEqualTo(10);
    assertThat(isMutable(built)).isFalse();
  }

  @Test
  public void truncatedSubmessage_throwsInvalidProtocolBufferException() {
    // Field 10, wire type 2, length 10, only 2 bytes present.
    byte[] truncatedSub = new byte[] {(10 << 3) | 2, 10, 0x08, 0x01};
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> Proto3MessageLite.parseFrom(truncatedSub, EMPTY_REGISTRY));
  }

  @Test
  public void negativeSubmessageLength_throwsInvalidProtocolBufferException() {
    // Field 10, wire type 2, varint -1.
    byte[] negativeLen =
        new byte[] {(10 << 3) | 2, (byte) 0xff, (byte) 0xff, (byte) 0xff, (byte) 0xff, 0x0f};
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> Proto3MessageLite.parseFrom(negativeLen, EMPTY_REGISTRY));
  }

  @Test
  public void invalidUtf8InProto3String_throwsInvalidProtocolBufferException() {
    // Field 9, wire type 2, length 2, invalid UTF-8 bytes.
    byte[] invalidUtf8 = new byte[] {(9 << 3) | 2, 2, (byte) 0xc3, (byte) 0x28};
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> Proto3MessageLite.parseFrom(invalidUtf8, EMPTY_REGISTRY));
  }

  @Test
  public void missingRequiredField_throwsWithUnfinishedMessage() {
    byte[] empty = new byte[0];
    InvalidProtocolBufferException missingReq =
        assertThrows(
            InvalidProtocolBufferException.class,
            () -> V1MessageLite.parseFrom(empty, EMPTY_REGISTRY));
    assertThat(missingReq.getUnfinishedMessage()).isNotNull();
  }

  @Test
  public void recursionLimitExceeded_throwsInvalidProtocolBufferException() {
    RecursiveMessage.Builder deep = RecursiveMessage.newBuilder();
    for (int i = 0; i < 120; i++) {
      deep = RecursiveMessage.newBuilder().setRecurse(deep);
    }
    byte[] deepBytes = deep.build().toByteArray();
    assertThrows(
        InvalidProtocolBufferException.class,
        () -> RecursiveMessage.parseFrom(deepBytes, EMPTY_REGISTRY));
  }

  private static boolean isMutable(GeneratedMessageLite<?, ?> msg) {
    return msg.isMutable();
  }

  private static byte[] concat(byte[] a, byte[] b) {
    byte[] out = new byte[a.length + b.length];
    System.arraycopy(a, 0, out, 0, a.length);
    System.arraycopy(b, 0, out, a.length, b.length);
    return out;
  }
}
