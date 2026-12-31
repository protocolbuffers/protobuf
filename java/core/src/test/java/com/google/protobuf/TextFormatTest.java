// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static com.google.common.truth.Truth.assertThat;
import static com.google.common.truth.Truth.assertWithMessage;
import static com.google.protobuf.TestUtil.TEST_REQUIRED_INITIALIZED;
import static com.google.protobuf.TestUtil.TEST_REQUIRED_UNINITIALIZED;
import static proto2_unittest.UnittestProto.optionalInt32Extension;
import static org.junit.Assert.assertThrows;

import com.google.common.collect.ImmutableList;
import com.google.protobuf.DescriptorProtos.DescriptorProto;
import com.google.protobuf.DescriptorProtos.FieldDescriptorProto;
import com.google.protobuf.DescriptorProtos.FileDescriptorProto;
import com.google.protobuf.Descriptors.Descriptor;
import com.google.protobuf.Descriptors.FieldDescriptor;
import com.google.protobuf.Descriptors.FileDescriptor;
import com.google.protobuf.InvalidProtocolBufferException.RecursionLimitExceededException;
import com.google.protobuf.TextFormat.InvalidEscapeSequenceException;
import com.google.protobuf.TextFormat.Parser.SingularOverwritePolicy;
import com.google.protobuf.TextFormat.Printer.RecursionLimitBehavior;
import com.google.protobuf.testing.proto.TestProto3Optional;
import com.google.protobuf.testing.proto.TestProto3Optional.NestedEnum;
import any_test.AnyTestProto.TestAny;
import editions_unittest.GroupLikeFileScope;
import editions_unittest.MessageImport;
import editions_unittest.NotGroupLikeScope;
import editions_unittest.TestDelimited;
import editions_unittest.UnittestDelimited;
import map_test.MapTestProto.TestMap;
import proto2_unittest.UnittestMset.TestMessageSetExtension1;
import proto2_unittest.UnittestMset.TestMessageSetExtension2;
import proto2_unittest.UnittestProto.OneString;
import proto2_unittest.UnittestProto.TestAllExtensions;
import proto2_unittest.UnittestProto.TestAllTypes;
import proto2_unittest.UnittestProto.TestAllTypes.NestedMessage;
import proto2_unittest.UnittestProto.TestEmptyMessage;
import proto2_unittest.UnittestProto.TestOneof2;
import proto2_unittest.UnittestProto.TestRecursiveMessage;
import proto2_unittest.UnittestProto.TestRequired;
import proto2_unittest.UnittestProto.TestReservedFields;
import proto2_wireformat_unittest.UnittestMsetWireFormat.TestMessageSet;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;
import java.util.logging.Logger;
import org.junit.Test;
import org.junit.function.ThrowingRunnable;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

/** Test case for {@link TextFormat}. */
@RunWith(JUnit4.class)
public class TextFormatTest {

  // A basic string with different escapable characters for testing.
  private static final String ESCAPE_TEST_STRING =
      "\"A string with ' characters \n and \r newlines and \t tabs and \001 slashes \\";

  // A representation of the above string with all the characters escaped.
  private static final String ESCAPE_TEST_STRING_ESCAPED =
      "\\\"A string with \\' characters \\n and \\r newlines "
          + "and \\t tabs and \\001 slashes \\\\";

  private static final String EXOTIC_TEXT =
      ""
          + "repeated_int32: -1\n"
          + "repeated_int32: -2147483648\n"
          + "repeated_int64: -1,\n"
          + "repeated_int64: -9223372036854775808\n"
          + "repeated_uint32: 4294967295\n"
          + "repeated_uint32: 2147483648\n"
          + "repeated_uint64: 18446744073709551615\n"
          + "repeated_uint64: 9223372036854775808\n"
          + "repeated_double: 123.0\n"
          + "repeated_double: 123.5\n"
          + "repeated_double: 0.125\n"
          + "repeated_double: .125\n"
          + "repeated_double: -.125\n"
          + "repeated_double: .0\n"
          + "repeated_double: 1.23E17\n"
          + "repeated_double: 1.23E+17\n"
          + "repeated_double: -1.23e-17\n"
          + "repeated_double: .23e+17\n"
          + "repeated_double: -.23E17\n"
          + "repeated_double: 1.235E22\n"
          + "repeated_double: 1.235E-18\n"
          + "repeated_double: 123.456789\n"
          + "repeated_double: Infinity\n"
          + "repeated_double: -Infinity\n"
          + "repeated_double: NaN\n"
          + "repeated_string: \"\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\""
          + "\\341\\210\\264\"\n"
          + "repeated_bytes: \"\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\"\\376\"\n";

  private static final String CANONICAL_EXOTIC_TEXT =
      EXOTIC_TEXT
          .replace(": .", ": 0.")
          .replace(": -.", ": -0.") // short-form double
          .replace("23e", "23E")
          .replace("E+", "E")
          .replace("0.23E17", "2.3E16")
          .replace(",", "");

  private static final String MESSAGE_SET_TEXT =
      ""
          + "[proto2_unittest.TestMessageSetExtension1] {\n"
          + "  i: 123\n"
          + "}\n"
          + "[proto2_unittest.TestMessageSetExtension2] {\n"
          + "  str: \"foo\"\n"
          + "}\n";

  private static final String MESSAGE_SET_TEXT_WITH_REPEATED_EXTENSION =
      ""
          + "[proto2_unittest.TestMessageSetExtension1] {\n"
          + "  i: 123\n"
          + "}\n"
          + "[proto2_unittest.TestMessageSetExtension1] {\n"
          + "  i: 456\n"
          + "}\n";

  private static final TextFormat.Parser PARSER_ALLOWING_UNKNOWN_FIELDS =
      TextFormat.Parser.newBuilder().setAllowUnknownFields(true).build();

  private static final TextFormat.Parser PARSER_ALLOWING_UNKNOWN_EXTENSIONS =
      TextFormat.Parser.newBuilder().setAllowUnknownExtensions(true).build();

  private static final TextFormat.Parser PARSER_WITH_OVERWRITE_FORBIDDEN =
      TextFormat.Parser.newBuilder()
          .setSingularOverwritePolicy(SingularOverwritePolicy.FORBID_SINGULAR_OVERWRITES)
          .build();

  private static final TextFormat.Parser DEFAULT_PARSER = TextFormat.Parser.newBuilder().build();

  /** Print TestAllTypes and compare with golden file. */
  @Test
  public void testPrintMessage() throws Exception {
    String javaText = TextFormat.printer().printToString(TestUtil.getAllSet());

    assertThat(javaText).isEqualTo(TestUtil.ALL_FIELDS_SET_TEXT);
  }

  @Test
  // https://github.com/protocolbuffers/protobuf/issues/9447
  public void testCharacterNotInUnicodeBlock() throws TextFormat.InvalidEscapeSequenceException {
    ByteString actual = TextFormat.unescapeBytes("\\U000358da");
    assertThat(actual.size()).isEqualTo(4);
  }

  /** Print TestAllTypes as Builder and compare with golden file. */
  @Test
  public void testPrintMessageBuilder() throws Exception {
    String javaText = TextFormat.printer().printToString(TestUtil.getAllSetBuilder());

    assertThat(javaText).isEqualTo(TestUtil.ALL_FIELDS_SET_TEXT);
  }

  /** Print TestAllExtensions and compare with golden file. */
  @Test
  public void testPrintExtensions() throws Exception {
    String javaText = TextFormat.printer().printToString(TestUtil.getAllExtensionsSet());

    assertThat(javaText).isEqualTo(TestUtil.ALL_EXTENSIONS_SET_TEXT);
  }

  // Creates an example unknown field set.
  private UnknownFieldSet makeUnknownFieldSet() {

    return UnknownFieldSet.newBuilder()
        .addField(
            5,
            UnknownFieldSet.Field.newBuilder()
                .addVarint(1)
                .addFixed32(2)
                .addFixed64(3)
                .addLengthDelimited(ByteString.copyFromUtf8("4"))
                .addLengthDelimited(
                    UnknownFieldSet.newBuilder()
                        .addField(12, UnknownFieldSet.Field.newBuilder().addVarint(6).build())
                        .build()
                        .toByteString())
                .addGroup(
                    UnknownFieldSet.newBuilder()
                        .addField(10, UnknownFieldSet.Field.newBuilder().addVarint(5).build())
                        .build())
                .build())
        .addField(
            8, UnknownFieldSet.Field.newBuilder().addVarint(1).addVarint(2).addVarint(3).build())
        .addField(
            15,
            UnknownFieldSet.Field.newBuilder()
                .addVarint(0xABCDEF1234567890L)
                .addFixed32(0xABCD1234)
                .addFixed64(0xABCDEF1234567890L)
                .build())
        .build();
  }

  @Test
  public void testPrintUnknownFields() throws Exception {
    // Test printing of unknown fields in a message.

    TestEmptyMessage message =
        TestEmptyMessage.newBuilder().setUnknownFields(makeUnknownFieldSet()).build();

    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo(
            "5: 1\n"
                + "5: 0x00000002\n"
                + "5: 0x0000000000000003\n"
                + "5: \"4\"\n"
                + "5: {\n"
                + "  12: 6\n"
                + "}\n"
                + "5 {\n"
                + "  10: 5\n"
                + "}\n"
                + "8: 1\n"
                + "8: 2\n"
                + "8: 3\n"
                + "15: 12379813812177893520\n"
                + "15: 0xabcd1234\n"
                + "15: 0xabcdef1234567890\n");
  }

  @Test
  public void testPrintField() throws Exception {
    final FieldDescriptor dataField = OneString.getDescriptor().findFieldByName("data");
    assertThat(TextFormat.printer().printFieldToString(dataField, "test data"))
        .isEqualTo("data: \"test data\"\n");

    final FieldDescriptor optionalField =
        TestAllTypes.getDescriptor().findFieldByName("optional_nested_message");
    final Object value = NestedMessage.newBuilder().setBb(42).build();

    assertThat(TextFormat.printer().printFieldToString(optionalField, value))
        .isEqualTo("optional_nested_message {\n  bb: 42\n}\n");
  }

  @Test
  public void testPrintRepeatedFieldUsingShortRepeatedPrimitives_usesRegularNotationForMessageType()
      throws Exception {
    final FieldDescriptor repeatedMessageField =
        TestAllTypes.getDescriptor().findFieldByName("repeated_nested_message");
    assertThat(
            TextFormat.printer()
                .usingShortRepeatedPrimitives(true)
                .printFieldToString(
                    repeatedMessageField,
                    ImmutableList.of(
                        TestAllTypes.NestedMessage.getDefaultInstance(),
                        TestAllTypes.NestedMessage.getDefaultInstance())))
        .isEqualTo("repeated_nested_message {\n}\nrepeated_nested_message {\n}\n");
  }

  @Test
  public void testPrintRepeatedFieldUsingShortRepeatedPrimitives_usesShortNotationForPrimitiveType()
      throws Exception {
    final FieldDescriptor repeatedInt32Field =
        TestAllTypes.getDescriptor().findFieldByName("repeated_int32");
    assertThat(
            TextFormat.printer()
                .usingShortRepeatedPrimitives(true)
                .printFieldToString(repeatedInt32Field, ImmutableList.of(0)))
        .isEqualTo("repeated_int32: [0]\n");
    assertThat(
            TextFormat.printer()
                .usingShortRepeatedPrimitives(true)
                .printFieldToString(repeatedInt32Field, ImmutableList.of(0, 1, 2, 3)))
        .isEqualTo("repeated_int32: [0, 1, 2, 3]\n");
  }

  /**
   * Helper to construct a ByteString from a String containing only 8-bit characters. The characters
   * are converted directly to bytes, *not* encoded using UTF-8.
   */
  private ByteString bytes(String str) {
    return ByteString.copyFrom(str.getBytes(StandardCharsets.ISO_8859_1));
  }

  /**
   * Helper to construct a ByteString from a bunch of bytes. The inputs are actually ints so that I
   * can use hex notation and not get stupid errors about precision.
   */
  private ByteString bytes(int... bytesAsInts) {
    byte[] bytes = new byte[bytesAsInts.length];
    for (int i = 0; i < bytesAsInts.length; i++) {
      bytes[i] = (byte) bytesAsInts[i];
    }
    return ByteString.copyFrom(bytes);
  }

  @Test
  public void testPrintExotic() throws Exception {
    Message message =
        TestAllTypes.newBuilder()
            // Signed vs. unsigned numbers.
            .addRepeatedInt32(-1)
            .addRepeatedUint32(-1)
            .addRepeatedInt64(-1)
            .addRepeatedUint64(-1)
            .addRepeatedInt32(1 << 31)
            .addRepeatedUint32(1 << 31)
            .addRepeatedInt64(1L << 63)
            .addRepeatedUint64(1L << 63)

            // Floats of various precisions and exponents.
            .addRepeatedDouble(123)
            .addRepeatedDouble(123.5)
            .addRepeatedDouble(0.125)
            .addRepeatedDouble(.125)
            .addRepeatedDouble(-.125)
            .addRepeatedDouble(.0)
            .addRepeatedDouble(123e15)
            .addRepeatedDouble(123e15)
            .addRepeatedDouble(-1.23e-17)
            .addRepeatedDouble(.23e17)
            .addRepeatedDouble(-23e15)
            .addRepeatedDouble(123.5e20)
            .addRepeatedDouble(123.5e-20)
            .addRepeatedDouble(123.456789)
            .addRepeatedDouble(Double.POSITIVE_INFINITY)
            .addRepeatedDouble(Double.NEGATIVE_INFINITY)
            .addRepeatedDouble(Double.NaN)

            // Strings and bytes that needing escaping.
            .addRepeatedString("\0\001\007\b\f\n\r\t\013\\\'\"\u1234")
            .addRepeatedBytes(bytes("\0\001\007\b\f\n\r\t\013\\\'\"\u00fe"))
            .build();

    assertThat(TextFormat.printer().printToString(message)).isEqualTo(CANONICAL_EXOTIC_TEXT);
  }

  @Test
  public void testRoundtripProto3Optional() throws Exception {
    Message message =
        TestProto3Optional.newBuilder()
            .setOptionalInt32(1)
            .setOptionalInt64(2)
            .setOptionalNestedEnum(NestedEnum.BAZ)
            .build();
    TestProto3Optional.Builder message2 = TestProto3Optional.newBuilder();
    TextFormat.merge(TextFormat.printer().printToString(message), message2);

    assertThat(message2.hasOptionalInt32()).isTrue();
    assertThat(message2.hasOptionalInt64()).isTrue();
    assertThat(message2.hasOptionalNestedEnum()).isTrue();
    assertThat(message2.getOptionalInt32()).isEqualTo(1);
    assertThat(message2.getOptionalInt64()).isEqualTo(2);
    assertThat(message2.getOptionalNestedEnum()).isEqualTo(NestedEnum.BAZ);
  }

  @Test
  public void testPrintMessageSet() throws Exception {
    TestMessageSet messageSet =
        TestMessageSet.newBuilder()
            .setExtension(
                TestMessageSetExtension1.messageSetExtension,
                TestMessageSetExtension1.newBuilder().setI(123).build())
            .setExtension(
                TestMessageSetExtension2.messageSetExtension,
                TestMessageSetExtension2.newBuilder().setStr("foo").build())
            .build();

    assertThat(TextFormat.printer().printToString(messageSet)).isEqualTo(MESSAGE_SET_TEXT);
  }

  // =================================================================

  @Test
  public void testMerge() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(TestUtil.ALL_FIELDS_SET_TEXT, builder);
    TestUtil.assertAllFieldsSet(builder.build());
  }

  @Test
  public void testParse() throws Exception {
    TestUtil.assertAllFieldsSet(TextFormat.parse(TestUtil.ALL_FIELDS_SET_TEXT, TestAllTypes.class));
  }

  @Test
  public void testMergeInitialized() throws Exception {
    TestRequired.Builder builder = TestRequired.newBuilder();
    TextFormat.merge(TextFormat.printer().printToString(TEST_REQUIRED_INITIALIZED), builder);
    assertThat(TextFormat.printer().printToString(builder.buildPartial()))
        .isEqualTo(TextFormat.printer().printToString(TEST_REQUIRED_INITIALIZED));
    assertThat(builder.isInitialized()).isTrue();
  }

  @Test
  public void testParseInitialized() throws Exception {
    TestRequired parsed =
        TextFormat.parse(
            TextFormat.printer().printToString(TEST_REQUIRED_INITIALIZED), TestRequired.class);
    assertThat(TextFormat.printer().printToString(parsed))
        .isEqualTo(TextFormat.printer().printToString(TEST_REQUIRED_INITIALIZED));
    assertThat(parsed.isInitialized()).isTrue();
  }

  @Test
  public void testMergeUninitialized() throws Exception {
    TestRequired.Builder builder = TestRequired.newBuilder();
    TextFormat.merge(TextFormat.printer().printToString(TEST_REQUIRED_UNINITIALIZED), builder);
    assertThat(TextFormat.printer().printToString(builder.buildPartial()))
        .isEqualTo(TextFormat.printer().printToString(TEST_REQUIRED_UNINITIALIZED));
    assertThat(builder.isInitialized()).isFalse();
  }

  @Test
  public void testParseUninitialized() throws Exception {
    try {
      TextFormat.parse(
          TextFormat.printer().printToString(TEST_REQUIRED_UNINITIALIZED), TestRequired.class);
      assertWithMessage("Expected UninitializedMessageException.").fail();
    } catch (UninitializedMessageException e) {
      assertThat(e).hasMessageThat().isEqualTo("Message missing required fields: b, c");
    }
  }

  @Test
  public void testMergeReader() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(new StringReader(TestUtil.ALL_FIELDS_SET_TEXT), builder);
    TestUtil.assertAllFieldsSet(builder.build());
  }

  @Test
  public void testMergeExtensions() throws Exception {
    TestAllExtensions.Builder builder = TestAllExtensions.newBuilder();
    TextFormat.merge(
        TestUtil.ALL_EXTENSIONS_SET_TEXT, TestUtil.getFullExtensionRegistry(), builder);
    TestUtil.assertAllExtensionsSet(builder.build());
  }

  @Test
  public void testParseExtensions() throws Exception {
    TestUtil.assertAllExtensionsSet(
        TextFormat.parse(
            TestUtil.ALL_EXTENSIONS_SET_TEXT,
            TestUtil.getFullExtensionRegistry(),
            TestAllExtensions.class));
  }

  @Test
  public void testMergeAndParseCompatibility() throws Exception {
    String original =
        "repeated_float: inf\n"
            + "repeated_float: -inf\n"
            + "repeated_float: nan\n"
            + "repeated_float: inff\n"
            + "repeated_float: -inff\n"
            + "repeated_float: nanf\n"
            + "repeated_float: 1.0f\n"
            + "repeated_float: infinityf\n"
            + "repeated_float: -Infinityf\n"
            + "repeated_double: infinity\n"
            + "repeated_double: -infinity\n"
            + "repeated_double: nan\n";
    String canonical =
        "repeated_float: Infinity\n"
            + "repeated_float: -Infinity\n"
            + "repeated_float: NaN\n"
            + "repeated_float: Infinity\n"
            + "repeated_float: -Infinity\n"
            + "repeated_float: NaN\n"
            + "repeated_float: 1.0\n"
            + "repeated_float: Infinity\n"
            + "repeated_float: -Infinity\n"
            + "repeated_double: Infinity\n"
            + "repeated_double: -Infinity\n"
            + "repeated_double: NaN\n";

    // Test merge().
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(original, builder);
    assertThat(TextFormat.printer().printToString(builder.build())).isEqualTo(canonical);

    // Test parse().
    assertThat(TextFormat.printer().printToString(TextFormat.parse(original, TestAllTypes.class)))
        .isEqualTo(canonical);
  }

  @Test
  public void testMergeAndParseExotic() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(EXOTIC_TEXT, builder);

    // Too lazy to check things individually.  Don't try to debug this
    // if testPrintExotic() is failing.
    assertThat(TextFormat.printer().printToString(builder.build()))
        .isEqualTo(CANONICAL_EXOTIC_TEXT);
    assertThat(
            TextFormat.printer().printToString(TextFormat.parse(EXOTIC_TEXT, TestAllTypes.class)))
        .isEqualTo(CANONICAL_EXOTIC_TEXT);
  }

  @Test
  public void testMergeMessageSet() throws Exception {
    ExtensionRegistry extensionRegistry = ExtensionRegistry.newInstance();
    extensionRegistry.add(TestMessageSetExtension1.messageSetExtension);
    extensionRegistry.add(TestMessageSetExtension2.messageSetExtension);

    TestMessageSet.Builder builder = TestMessageSet.newBuilder();
    TextFormat.merge(MESSAGE_SET_TEXT, extensionRegistry, builder);
    TestMessageSet messageSet = builder.build();

    assertThat(messageSet.hasExtension(TestMessageSetExtension1.messageSetExtension)).isTrue();
    assertThat(messageSet.getExtension(TestMessageSetExtension1.messageSetExtension).getI())
        .isEqualTo(123);
    assertThat(messageSet.hasExtension(TestMessageSetExtension2.messageSetExtension)).isTrue();
    assertThat(messageSet.getExtension(TestMessageSetExtension2.messageSetExtension).getStr())
        .isEqualTo("foo");

    builder = TestMessageSet.newBuilder();
    TextFormat.merge(MESSAGE_SET_TEXT_WITH_REPEATED_EXTENSION, extensionRegistry, builder);
    messageSet = builder.build();
    assertThat(messageSet.getExtension(TestMessageSetExtension1.messageSetExtension).getI())
        .isEqualTo(456);
  }

  @Test
  public void testMergeMessageSetWithOverwriteForbidden() throws Exception {
    ExtensionRegistry extensionRegistry = ExtensionRegistry.newInstance();
    extensionRegistry.add(TestMessageSetExtension1.messageSetExtension);
    extensionRegistry.add(TestMessageSetExtension2.messageSetExtension);

    TestMessageSet.Builder builder = TestMessageSet.newBuilder();
    PARSER_WITH_OVERWRITE_FORBIDDEN.merge(MESSAGE_SET_TEXT, extensionRegistry, builder);
    TestMessageSet messageSet = builder.build();
    assertThat(messageSet.getExtension(TestMessageSetExtension1.messageSetExtension).getI())
        .isEqualTo(123);
    assertThat(messageSet.getExtension(TestMessageSetExtension2.messageSetExtension).getStr())
        .isEqualTo("foo");

    builder = TestMessageSet.newBuilder();
    try {
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(
          MESSAGE_SET_TEXT_WITH_REPEATED_EXTENSION, extensionRegistry, builder);
      assertWithMessage("expected parse exception").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "4:42: Non-repeated field "
                  + "\"proto2_unittest.TestMessageSetExtension1.message_set_extension\""
                  + " cannot be overwritten.");
    }
  }

  @Test
  public void testMergeNumericEnum() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge("optional_nested_enum: 2", builder);
    assertThat(builder.getOptionalNestedEnum()).isEqualTo(TestAllTypes.NestedEnum.BAR);
  }

  @Test
  public void testMergeAngleBrackets() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge("OptionalGroup: < a: 1 >", builder);
    assertThat(builder.hasOptionalGroup()).isTrue();
    assertThat(builder.getOptionalGroup().getA()).isEqualTo(1);
  }

  @Test
  public void testMergeComment() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(
        "# this is a comment\n"
            + "optional_int32: 1  # another comment\n"
            + "optional_int64: 2\n"
            + "# EOF comment",
        builder);
    assertThat(builder.getOptionalInt32()).isEqualTo(1);
    assertThat(builder.getOptionalInt64()).isEqualTo(2);
  }

  @Test
  public void testPrintAny_customBuiltTypeRegistry() throws Exception {
    TestAny testAny =
        TestAny.newBuilder()
            .setValue(
                Any.newBuilder()
                    .setTypeUrl("type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
                    .setValue(
                        TestAllTypes.newBuilder().setOptionalInt32(12345).build().toByteString())
                    .build())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected =
        "value {\n"
            + "  [type.googleapis.com/proto2_unittest.TestAllTypes] {\n"
            + "    optional_int32: 12345\n"
            + "  }\n"
            + "}\n";
    assertThat(actual).isEqualTo(expected);
  }

  private static Descriptor createDescriptorForAny(FieldDescriptorProto... fields)
      throws Exception {
    FileDescriptor fileDescriptor =
        FileDescriptor.buildFrom(
            FileDescriptorProto.newBuilder()
                .setName("any.proto")
                .setPackage("google.protobuf")
                .setSyntax("proto3")
                .addMessageType(
                    DescriptorProto.newBuilder().setName("Any").addAllField(Arrays.asList(fields)))
                .build(),
            new FileDescriptor[0]);
    return fileDescriptor.getMessageTypes().get(0);
  }

  @Test
  public void testPrintAny_anyWithDynamicMessage() throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("type_url")
                .setNumber(1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build(),
            FieldDescriptorProto.newBuilder()
                .setName("value")
                .setNumber(2)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_BYTES)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(1),
                "type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
            .setField(
                descriptor.findFieldByNumber(2),
                TestAllTypes.newBuilder().setOptionalInt32(12345).build().toByteString())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected =
        "[type.googleapis.com/proto2_unittest.TestAllTypes] {\n"
            + "  optional_int32: 12345\n"
            + "}\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testPrintAny_anyWithDynamicMessageContainingExtensionTreatedAsUnknown()
      throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("type_url")
                .setNumber(1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build(),
            FieldDescriptorProto.newBuilder()
                .setName("value")
                .setNumber(2)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_BYTES)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(1),
                "type.googleapis.com/" + TestAllExtensions.getDescriptor().getFullName())
            .setField(
                descriptor.findFieldByNumber(2),
                TestAllExtensions.newBuilder()
                    .setExtension(optionalInt32Extension, 12345)
                    .build()
                    .toByteString())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected = "[type.googleapis.com/proto2_unittest.TestAllExtensions] {\n  1: 12345\n}\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testPrintAny_anyWithDynamicMessageContainingExtensionWithRegistry() throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("type_url")
                .setNumber(1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build(),
            FieldDescriptorProto.newBuilder()
                .setName("value")
                .setNumber(2)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_BYTES)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(1),
                "type.googleapis.com/" + TestAllExtensions.getDescriptor().getFullName())
            .setField(
                descriptor.findFieldByNumber(2),
                TestAllExtensions.newBuilder()
                    .setExtension(optionalInt32Extension, 12345)
                    .build()
                    .toByteString())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .usingExtensionRegistry(TestUtil.getFullExtensionRegistry())
            .printToString(testAny);
    String expected =
        "[type.googleapis.com/proto2_unittest.TestAllExtensions] {\n"
            + "  [proto2_unittest.optional_int32_extension]: 12345\n"
            + "}\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testPrintAny_anyFromWithNoValueField() throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("type_url")
                .setNumber(1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(1),
                "type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected = "type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testPrintAny_anyFromWithNoTypeUrlField() throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("value")
                .setNumber(2)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_BYTES)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(2),
                TestAllTypes.newBuilder().setOptionalInt32(12345).build().toByteString())
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected = "value: \"\\b\\271`\"\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testPrintAny_anyWithInvalidFieldType() throws Exception {
    Descriptor descriptor =
        createDescriptorForAny(
            FieldDescriptorProto.newBuilder()
                .setName("type_url")
                .setNumber(1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build(),
            FieldDescriptorProto.newBuilder()
                .setName("value")
                .setNumber(2)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_STRING)
                .build());
    DynamicMessage testAny =
        DynamicMessage.newBuilder(descriptor)
            .setField(
                descriptor.findFieldByNumber(1),
                "type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
            .setField(descriptor.findFieldByNumber(2), "test")
            .build();
    String actual =
        TextFormat.printer()
            .usingTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .printToString(testAny);
    String expected =
        "type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"\n" + "value: \"test\"\n";
    assertThat(actual).isEqualTo(expected);
  }

  @Test
  public void testMergeAny_customBuiltTypeRegistry() throws Exception {
    TestAny.Builder builder = TestAny.newBuilder();
    TextFormat.Parser.newBuilder()
        .setTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
        .build()
        .merge(
            "value: {\n"
                + "[type.googleapis.com/proto2_unittest.TestAllTypes] {\n"
                + "optional_int32: 12345\n"
                + "optional_nested_message {\n"
                + "  bb: 123\n"
                + "}\n"
                + "}\n"
                + "}",
            builder);
    assertThat(builder.build())
        .isEqualTo(
            TestAny.newBuilder()
                .setValue(
                    Any.newBuilder()
                        .setTypeUrl(
                            "type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
                        .setValue(
                            TestAllTypes.newBuilder()
                                .setOptionalInt32(12345)
                                .setOptionalNestedMessage(
                                    TestAllTypes.NestedMessage.newBuilder().setBb(123))
                                .build()
                                .toByteString())
                        .build())
                .build());
  }

  private void assertParseError(String error, String text) {
    // Test merge().
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    try {
      TextFormat.merge(text, TestUtil.getFullExtensionRegistry(), builder);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo(error);
    }

    // Test parse().
    try {
      TextFormat.parse(text, TestUtil.getFullExtensionRegistry(), TestAllTypes.class);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo(error);
    }
  }

  private void assertParseErrorWithUnknownFields(String error, String text) {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    try {
      PARSER_ALLOWING_UNKNOWN_FIELDS.merge(text, TestUtil.getFullExtensionRegistry(), builder);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo(error);
    }
  }

  @CanIgnoreReturnValue
  private TestAllTypes assertParseSuccessWithUnknownFields(String text)
      throws TextFormat.ParseException {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    PARSER_ALLOWING_UNKNOWN_FIELDS.merge(text, TestUtil.getFullExtensionRegistry(), builder);
    return builder.build();
  }

  private void assertParseErrorWithUnknownExtensions(String error, String text) {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    try {
      PARSER_ALLOWING_UNKNOWN_EXTENSIONS.merge(text, builder);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo(error);
    }
  }

  @CanIgnoreReturnValue
  private TestAllTypes assertParseSuccessWithUnknownExtensions(String text)
      throws TextFormat.ParseException {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    PARSER_ALLOWING_UNKNOWN_EXTENSIONS.merge(text, builder);
    return builder.build();
  }

  private void assertParseErrorWithOverwriteForbidden(String error, String text) {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    try {
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, TestUtil.getFullExtensionRegistry(), builder);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo(error);
    }
  }

  @CanIgnoreReturnValue
  private TestAllTypes assertParseSuccessWithOverwriteForbidden(String text)
      throws TextFormat.ParseException {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, TestUtil.getFullExtensionRegistry(), builder);
    return builder.build();
  }

  @Test
  public void testParseErrors() throws Exception {
    assertParseError("1:16: Expected \":\".", "optional_int32 123");
    assertParseError("1:23: Expected identifier. Found '?'", "optional_nested_enum: ?");
    assertParseError(
        "1:18: Couldn't parse integer: Number must be positive: -1", "optional_uint32: -1");
    assertParseError(
        "1:17: Couldn't parse integer: Number out of range for 32-bit signed "
            + "integer: 82301481290849012385230157",
        "optional_int32: 82301481290849012385230157");
    assertParseError(
        "1:16: Expected \"true\" or \"false\". Found \"maybe\".", "optional_bool: maybe");
    assertParseError("1:16: Expected \"true\" or \"false\". Found \"2\".", "optional_bool: 2");
    assertParseError("1:18: Expected string.", "optional_string: 123");
    assertParseError("1:18: String missing ending quote.", "optional_string: \"ueoauaoe");
    assertParseError(
        "1:18: String missing ending quote.", "optional_string: \"ueoauaoe\noptional_int32: 123");
    assertParseError("1:18: Invalid escape sequence: '\\z'", "optional_string: \"\\z\"");
    assertParseError(
        "1:18: String missing ending quote.", "optional_string: \"ueoauaoe\noptional_int32: 123");
    assertParseError(
        "1:2: Input contains unknown fields and/or extensions:\n"
            + "1:2:\tproto2_unittest.TestAllTypes.[nosuchext]",
        "[nosuchext]: 123");
    assertParseError(
        "1:18: Extension \"proto2_unittest.optional_int32_extension\" does "
            + "not extend message type \"proto2_unittest.TestAllTypes\".",
        "[proto2_unittest.optional_int32_extension]: 123");
    assertParseError(
        "1:1: Input contains unknown fields and/or extensions:\n"
            + "1:1:\tproto2_unittest.TestAllTypes.nosuchfield",
        "nosuchfield: 123");
    assertParseError("1:21: Expected \">\".", "OptionalGroup < a: 1");
    assertParseError(
        "1:23: Enum type \"proto2_unittest.TestAllTypes.NestedEnum\" has no "
            + "value named \"NO_SUCH_VALUE\".",
        "optional_nested_enum: NO_SUCH_VALUE");
    assertParseError(
        "1:23: Enum type \"proto2_unittest.TestAllTypes.NestedEnum\" has no "
            + "value with number 123.",
        "optional_nested_enum: 123");
    assertParseError("1:18: Couldn't parse number: For input string: \".\"", "repeated_double: .");
    assertParseError(
        "1:18: Couldn't parse number: For input string: \".+\"", "repeated_double: .+");

    // Delimiters must match.
    assertParseError("1:22: Expected identifier. Found '}'", "OptionalGroup < a: 1 }");
    assertParseError("1:22: Expected identifier. Found '>'", "OptionalGroup { a: 1 >");
  }

  // =================================================================
  @Test
  public void testEscapeQuestionMark() throws InvalidEscapeSequenceException {
    assertThat(TextFormat.unescapeText("?")).isEqualTo("?");
    assertThat(TextFormat.unescapeText("\\?")).isEqualTo("?");
  }

  @Test
  public void testEscape() throws Exception {
    // Escape sequences.
    assertThat(TextFormat.escapeBytes(bytes("\0\001\007\b\f\n\r\t\013\\\'\"\177")))
        .isEqualTo("\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\"\\177");
    assertThat(TextFormat.escapeText("\0\001\007\b\f\n\r\t\013\\\'\"\177"))
        .isEqualTo("\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\"\\177");
    assertThat(TextFormat.unescapeBytes("\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\""))
        .isEqualTo(bytes("\0\001\007\b\f\n\r\t\013\\\'\""));
    assertThat(TextFormat.unescapeText("\\000\\001\\a\\b\\f\\n\\r\\t\\v\\\\\\'\\\""))
        .isEqualTo("\0\001\007\b\f\n\r\t\013\\\'\"");

    String quotesAndBackslashOnly = "\\\"\'\\";
    assertThat(TextFormat.escapeText(quotesAndBackslashOnly)).isEqualTo("\\\\\\\"\\\'\\\\");
    assertThat(TextFormat.unescapeText(TextFormat.escapeText(quotesAndBackslashOnly)))
        .isEqualTo(quotesAndBackslashOnly);

    assertThat(TextFormat.escapeText(ESCAPE_TEST_STRING)).isEqualTo(ESCAPE_TEST_STRING_ESCAPED);
    assertThat(TextFormat.unescapeText(ESCAPE_TEST_STRING_ESCAPED)).isEqualTo(ESCAPE_TEST_STRING);
    assertThat(TextFormat.escapeText("foo\nbar")).isEqualTo("foo\\nbar");
    assertThat(TextFormat.unescapeText("foo\\nbar")).isEqualTo("foo\nbar");

    // Invariant
    assertThat(TextFormat.escapeBytes(bytes("hello"))).isEqualTo("hello");
    assertThat(TextFormat.escapeText("hello")).isEqualTo("hello");
    assertThat(TextFormat.unescapeBytes("hello")).isEqualTo(bytes("hello"));
    assertThat(TextFormat.unescapeText("hello")).isEqualTo("hello");

    // Unicode handling.
    assertThat(TextFormat.escapeText("\u1234")).isEqualTo("\\341\\210\\264");
    assertThat(TextFormat.escapeBytes(bytes(0xe1, 0x88, 0xb4))).isEqualTo("\\341\\210\\264");
    assertThat(TextFormat.unescapeText("\\341\\210\\264")).isEqualTo("\u1234");
    assertThat(TextFormat.unescapeBytes("\\341\\210\\264")).isEqualTo(bytes(0xe1, 0x88, 0xb4));
    assertThat(TextFormat.unescapeText("\\xe1\\x88\\xb4")).isEqualTo("\u1234");
    assertThat(TextFormat.unescapeBytes("\\xe1\\x88\\xb4")).isEqualTo(bytes(0xe1, 0x88, 0xb4));
    assertThat(TextFormat.unescapeText("\\u1234")).isEqualTo("\u1234");
    assertThat(TextFormat.unescapeBytes("\\u1234")).isEqualTo(bytes(0xe1, 0x88, 0xb4));
    assertThat(TextFormat.unescapeBytes("\\U00001234")).isEqualTo(bytes(0xe1, 0x88, 0xb4));
    assertThat(TextFormat.unescapeText("\\xf0\\x90\\x90\\xb7"))
        .isEqualTo(new String(new int[] {0x10437}, 0, 1));
    assertThat(TextFormat.unescapeBytes("\\U00010437")).isEqualTo(bytes(0xf0, 0x90, 0x90, 0xb7));

    // Handling of strings with unescaped Unicode characters > 255.
    final String zh = "\u9999\u6e2f\u4e0a\u6d77\ud84f\udf80\u8c50\u9280\u884c";
    ByteString zhByteString = ByteString.copyFromUtf8(zh);
    assertThat(TextFormat.unescapeBytes(zh)).isEqualTo(zhByteString);

    // Errors.
    try {
      TextFormat.unescapeText("\\x");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      // success
    }

    try {
      TextFormat.unescapeText("\\z");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      // success
    }

    try {
      TextFormat.unescapeText("\\");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      // success
    }

    try {
      TextFormat.unescapeText("\\u");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\u' with too few hex chars");
    }

    try {
      TextFormat.unescapeText("\\ud800");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\u' refers to a surrogate");
    }

    try {
      TextFormat.unescapeText("\\ud800\\u1234");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\u' refers to a surrogate");
    }

    try {
      TextFormat.unescapeText("\\udc00");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\u' refers to a surrogate");
    }

    try {
      TextFormat.unescapeText("\\ud801\\udc37");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\u' refers to a surrogate");
    }

    try {
      TextFormat.unescapeText("\\U1234");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\U' with too few hex chars");
    }

    try {
      TextFormat.unescapeText("\\U1234no more hex");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\U' with too few hex chars");
    }

    try {
      TextFormat.unescapeText("\\U00110000");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\U00110000' is not a valid code point value");
    }

    try {
      TextFormat.unescapeText("\\U0000d801\\U00000dc37");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.InvalidEscapeSequenceException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo("Invalid escape sequence: '\\U0000d801' refers to a surrogate code unit");
    }
  }

  @Test
  public void testParseInteger() throws Exception {
    assertThat(TextFormat.parseInt32("0")).isEqualTo(0);
    assertThat(TextFormat.parseInt32("1")).isEqualTo(1);
    assertThat(TextFormat.parseInt32("-1")).isEqualTo(-1);
    assertThat(TextFormat.parseInt32("12345")).isEqualTo(12345);
    assertThat(TextFormat.parseInt32("-12345")).isEqualTo(-12345);
    assertThat(TextFormat.parseInt32("2147483647")).isEqualTo(2147483647);
    assertThat(TextFormat.parseInt32("-2147483648")).isEqualTo(-2147483648);

    assertThat(TextFormat.parseUInt32("0")).isEqualTo(0);
    assertThat(TextFormat.parseUInt32("1")).isEqualTo(1);
    assertThat(TextFormat.parseUInt32("12345")).isEqualTo(12345);
    assertThat(TextFormat.parseUInt32("2147483647")).isEqualTo(2147483647);
    assertThat(TextFormat.parseUInt32("2147483648")).isEqualTo((int) 2147483648L);
    assertThat(TextFormat.parseUInt32("4294967295")).isEqualTo((int) 4294967295L);

    assertThat(TextFormat.parseInt64("0")).isEqualTo(0L);
    assertThat(TextFormat.parseInt64("1")).isEqualTo(1L);
    assertThat(TextFormat.parseInt64("-1")).isEqualTo(-1L);
    assertThat(TextFormat.parseInt64("12345")).isEqualTo(12345L);
    assertThat(TextFormat.parseInt64("-12345")).isEqualTo(-12345L);
    assertThat(TextFormat.parseInt64("2147483647")).isEqualTo(2147483647L);
    assertThat(TextFormat.parseInt64("-2147483648")).isEqualTo(-2147483648L);
    assertThat(TextFormat.parseInt64("4294967295")).isEqualTo(4294967295L);
    assertThat(TextFormat.parseInt64("4294967296")).isEqualTo(4294967296L);
    assertThat(TextFormat.parseInt64("9223372036854775807")).isEqualTo(9223372036854775807L);
    assertThat(TextFormat.parseInt64("-9223372036854775808")).isEqualTo(-9223372036854775808L);

    assertThat(TextFormat.parseUInt64("0")).isEqualTo(0L);
    assertThat(TextFormat.parseUInt64("1")).isEqualTo(1L);
    assertThat(TextFormat.parseUInt64("12345")).isEqualTo(12345L);
    assertThat(TextFormat.parseUInt64("2147483647")).isEqualTo(2147483647L);
    assertThat(TextFormat.parseUInt64("4294967295")).isEqualTo(4294967295L);
    assertThat(TextFormat.parseUInt64("4294967296")).isEqualTo(4294967296L);
    assertThat(TextFormat.parseUInt64("9223372036854775807")).isEqualTo(9223372036854775807L);
    assertThat(TextFormat.parseUInt64("9223372036854775808")).isEqualTo(-9223372036854775808L);
    assertThat(TextFormat.parseUInt64("18446744073709551615")).isEqualTo(-1L);

    // Hex
    assertThat(TextFormat.parseInt32("0x1234abcd")).isEqualTo(0x1234abcd);
    assertThat(TextFormat.parseInt32("-0x1234abcd")).isEqualTo(-0x1234abcd);
    assertThat(TextFormat.parseUInt64("0xffffffffffffffff")).isEqualTo(-1);
    assertThat(TextFormat.parseInt64("0x7fffffffffffffff")).isEqualTo(0x7fffffffffffffffL);

    // Octal
    assertThat(TextFormat.parseInt32("01234567")).isEqualTo(01234567);

    // Out-of-range
    try {
      TextFormat.parseInt32("2147483648");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseInt32("-2147483649");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseUInt32("4294967296");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseUInt32("-1");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseInt64("9223372036854775808");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseInt64("-9223372036854775809");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseUInt64("18446744073709551616");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    try {
      TextFormat.parseUInt64("-1");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }

    // Not a number.
    try {
      TextFormat.parseInt32("abcd");
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (NumberFormatException e) {
      // success
    }
  }

  @Test
  public void testParseString() throws Exception {
    final String zh = "\u9999\u6e2f\u4e0a\u6d77\ud84f\udf80\u8c50\u9280\u884c";
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge("optional_string: \"" + zh + "\"", builder);
    assertThat(builder.getOptionalString()).isEqualTo(zh);
  }

  @Test
  public void testParseLongString() throws Exception {
    String longText =
        "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890"
            + "123456789012345678901234567890123456789012345678901234567890";

    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge("optional_string: \"" + longText + "\"", builder);
    assertThat(builder.getOptionalString()).isEqualTo(longText);
  }

  @Test
  public void testParseBoolean() throws Exception {
    String goodText =
        "repeated_bool: t  repeated_bool : 0\n"
            + "repeated_bool :f repeated_bool:1\n"
            + "repeated_bool: False repeated_bool: True";
    String goodTextCanonical =
        "repeated_bool: true\n"
            + "repeated_bool: false\n"
            + "repeated_bool: false\n"
            + "repeated_bool: true\n"
            + "repeated_bool: false\n"
            + "repeated_bool: true\n";
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(goodText, builder);
    assertThat(TextFormat.printer().printToString(builder.build())).isEqualTo(goodTextCanonical);

    try {
      TestAllTypes.Builder badBuilder = TestAllTypes.newBuilder();
      TextFormat.merge("optional_bool:2", badBuilder);
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.ParseException e) {
      // success
    }
    try {
      TestAllTypes.Builder badBuilder = TestAllTypes.newBuilder();
      TextFormat.merge("optional_bool: foo", badBuilder);
      assertWithMessage("Should have thrown an exception.").fail();
    } catch (TextFormat.ParseException e) {
      // success
    }
  }

  @Test
  public void testParseAdjacentStringLiterals() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge("optional_string: \"foo\" 'corge' \"grault\"", builder);
    assertThat(builder.getOptionalString()).isEqualTo("foocorgegrault");
  }

  @Test
  public void testPrintFieldValue() throws Exception {
    assertPrintFieldValue("\"Hello\"", "Hello", "repeated_string");
    assertPrintFieldValue("123.0", 123f, "repeated_float");
    assertPrintFieldValue("123.0", 123d, "repeated_double");
    assertPrintFieldValue("123", 123, "repeated_int32");
    assertPrintFieldValue("123", 123L, "repeated_int64");
    assertPrintFieldValue("true", true, "repeated_bool");
    assertPrintFieldValue("4294967295", 0xFFFFFFFF, "repeated_uint32");
    assertPrintFieldValue("18446744073709551615", 0xFFFFFFFFFFFFFFFFL, "repeated_uint64");
    assertPrintFieldValue(
        "\"\\001\\002\\003\"", ByteString.copyFrom(new byte[] {1, 2, 3}), "repeated_bytes");
  }

  private void assertPrintFieldValue(String expect, Object value, String fieldName)
      throws Exception {
    StringBuilder sb = new StringBuilder();
    TextFormat.printer()
        .printFieldValue(TestAllTypes.getDescriptor().findFieldByName(fieldName), value, sb);
    assertThat(sb.toString()).isEqualTo(expect);
  }

  @Test
  public void testPrintFieldValueThrows() throws Exception {
    assertPrintFieldThrowsClassCastException(5, "repeated_string");
    assertPrintFieldThrowsClassCastException(5L, "repeated_string");
    assertPrintFieldThrowsClassCastException(ByteString.EMPTY, "repeated_string");
    assertPrintFieldThrowsClassCastException(5, "repeated_float");
    assertPrintFieldThrowsClassCastException(5D, "repeated_float");
    assertPrintFieldThrowsClassCastException("text", "repeated_float");
    assertPrintFieldThrowsClassCastException(5, "repeated_double");
    assertPrintFieldThrowsClassCastException(5F, "repeated_double");
    assertPrintFieldThrowsClassCastException("text", "repeated_double");
    assertPrintFieldThrowsClassCastException(123L, "repeated_int32");
    assertPrintFieldThrowsClassCastException(123, "repeated_int64");
    assertPrintFieldThrowsClassCastException(1, "repeated_bytes");
  }

  private void assertPrintFieldThrowsClassCastException(final Object value, String fieldName)
      throws Exception {
    final StringBuilder stringBuilder = new StringBuilder();
    final FieldDescriptor fieldDescriptor = TestAllTypes.getDescriptor().findFieldByName(fieldName);
    assertThrows(
        ClassCastException.class,
        new ThrowingRunnable() {
          @Override
          public void run() throws Throwable {
            TextFormat.printer().printFieldValue(fieldDescriptor, value, stringBuilder);
          }
        });
  }

  @Test
  public void testShortDebugString() {
    assertThat(
            TextFormat.shortDebugString(
                TestAllTypes.newBuilder()
                    .addRepeatedInt32(1)
                    .addRepeatedUint32(2)
                    .setOptionalNestedMessage(NestedMessage.newBuilder().setBb(42).build())
                    .build()))
        .isEqualTo("optional_nested_message { bb: 42 } repeated_int32: 1 repeated_uint32: 2");
  }

  @Test
  @SuppressWarnings("InlineMeInliner") // We still want to test the actual method behavior.
  public void testShortDebugString_field() {
    final FieldDescriptor dataField = OneString.getDescriptor().findFieldByName("data");
    assertThat(TextFormat.printer().shortDebugString(dataField, "test data"))
        .isEqualTo("data: \"test data\"");

    final FieldDescriptor optionalField =
        TestAllTypes.getDescriptor().findFieldByName("optional_nested_message");
    final Object value = NestedMessage.newBuilder().setBb(42).build();

    assertThat(TextFormat.printer().shortDebugString(optionalField, value))
        .isEqualTo("optional_nested_message { bb: 42 }");
  }

  @Test
  @SuppressWarnings("InlineMeInliner") // We still want to test the actual method behavior.
  public void testShortDebugString_unknown() {
    assertThat(TextFormat.printer().shortDebugString(makeUnknownFieldSet()))
        .isEqualTo(
            "5: 1 5: 0x00000002 5: 0x0000000000000003 5: \"4\" 5: { 12: 6 } 5 { 10: 5 }"
                + " 8: 1 8: 2 8: 3 15: 12379813812177893520 15: 0xabcd1234 15:"
                + " 0xabcdef1234567890");
  }

  @Test
  public void testPrintToUnicodeString() throws Exception {
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(
                    TestAllTypes.newBuilder()
                        .setOptionalString("abc\u3042efg")
                        .setOptionalBytes(bytes(0xe3, 0x81, 0x82))
                        .addRepeatedString("\u3093XYZ")
                        .build()))
        .isEqualTo(
            "optional_string: \"abc\u3042efg\"\n"
                + "optional_bytes: \"\\343\\201\\202\"\n"
                + "repeated_string: \"\u3093XYZ\"\n");

    // Double quotes and backslashes should be escaped
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(TestAllTypes.newBuilder().setOptionalString("a\\bc\"ef\"g").build()))
        .isEqualTo("optional_string: \"a\\\\bc\\\"ef\\\"g\"\n");

    // Test escaping roundtrip
    TestAllTypes message = TestAllTypes.newBuilder().setOptionalString("a\\bc\\\"ef\"g").build();
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(TextFormat.printer().escapingNonAscii(false).printToString(message), builder);
    assertThat(builder.getOptionalString()).isEqualTo(message.getOptionalString());
  }

  @Test
  public void testPrintToUnicodeStringWithNewlines() throws Exception {
    // No newlines at start and end
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(
                    TestAllTypes.newBuilder()
                        .setOptionalString("test newlines\n\nin\nstring")
                        .build()))
        .isEqualTo("optional_string: \"test newlines\\n\\nin\\nstring\"\n");

    // Newlines at start and end
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(
                    TestAllTypes.newBuilder()
                        .setOptionalString("\ntest\nnewlines\n\nin\nstring\n")
                        .build()))
        .isEqualTo("optional_string: \"\\ntest\\nnewlines\\n\\nin\\nstring\\n\"\n");

    // Strings with 0, 1 and 2 newlines.
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(TestAllTypes.newBuilder().setOptionalString("").build()))
        .isEqualTo("optional_string: \"\"\n");
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(TestAllTypes.newBuilder().setOptionalString("\n").build()))
        .isEqualTo("optional_string: \"\\n\"\n");
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(TestAllTypes.newBuilder().setOptionalString("\n\n").build()))
        .isEqualTo("optional_string: \"\\n\\n\"\n");

    // Test escaping roundtrip
    TestAllTypes message =
        TestAllTypes.newBuilder().setOptionalString("\ntest\nnewlines\n\nin\nstring\n").build();
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();
    TextFormat.merge(TextFormat.printer().escapingNonAscii(false).printToString(message), builder);
    assertThat(builder.getOptionalString()).isEqualTo(message.getOptionalString());
  }

  @Test
  public void testPrintToUnicodeString_unknown() {
    assertThat(
            TextFormat.printer()
                .escapingNonAscii(false)
                .printToString(
                    UnknownFieldSet.newBuilder()
                        .addField(
                            1,
                            UnknownFieldSet.Field.newBuilder()
                                .addLengthDelimited(bytes(0xe3, 0x81, 0x82))
                                .build())
                        .build()))
        .isEqualTo("1: \"\\343\\201\\202\"\n");
  }

  @Test
  public void testParseUnknownExtensions() throws Exception {
    TestUtil.TestLogHandler logHandler = new TestUtil.TestLogHandler();
    Logger logger = Logger.getLogger(TextFormat.class.getName());
    logger.addHandler(logHandler);
    // Test unknown extension can pass.
    assertParseSuccessWithUnknownExtensions("[unknown_extension]: 123");
    assertParseSuccessWithUnknownExtensions(
        "[unknown_extension]: 123\n" + "[unknown_ext]: inf\n" + "[unknown]: 1.234");
    // Test warning messages.
    assertThat(logHandler.getStoredLogRecords().get(0).getMessage())
        .isEqualTo(
            "Input contains unknown fields and/or extensions:\n"
                + "1:2:\tproto2_unittest.TestAllTypes.[unknown_extension]");
    assertThat(logHandler.getStoredLogRecords().get(1).getMessage())
        .isEqualTo(
            "Input contains unknown fields and/or extensions:\n"
                + "1:2:\tproto2_unittest.TestAllTypes.[unknown_extension]\n"
                + "2:2:\tproto2_unittest.TestAllTypes.[unknown_ext]\n"
                + "3:2:\tproto2_unittest.TestAllTypes.[unknown]");

    // Test unknown field can not pass.
    assertParseErrorWithUnknownExtensions(
        "2:1: Input contains unknown fields and/or extensions:\n"
            + "1:2:\tproto2_unittest.TestAllTypes.[unknown_extension]\n"
            + "2:1:\tproto2_unittest.TestAllTypes.unknown_field",
        "[unknown_extension]: 1\n" + "unknown_field: 12345");
    assertParseErrorWithUnknownExtensions(
        "3:1: Input contains unknown fields and/or extensions:\n"
            + "1:2:\tproto2_unittest.TestAllTypes.[unknown_extension1]\n"
            + "2:2:\tproto2_unittest.TestAllTypes.[unknown_extension2]\n"
            + "3:1:\tproto2_unittest.TestAllTypes.unknown_field\n"
            + "4:2:\tproto2_unittest.TestAllTypes.[unknown_extension3]",
        "[unknown_extension1]: 1\n"
            + "[unknown_extension2]: 2\n"
            + "unknown_field: 12345\n"
            + "[unknown_extension3]: 3\n");
    assertParseErrorWithUnknownExtensions(
        "1:1: Input contains unknown fields and/or extensions:\n"
            + "1:1:\tproto2_unittest.TestAllTypes.unknown_field1\n"
            + "2:1:\tproto2_unittest.TestAllTypes.unknown_field2\n"
            + "3:2:\tproto2_unittest.TestAllTypes.[unknown_extension]\n"
            + "4:1:\tproto2_unittest.TestAllTypes.unknown_field3",
        "unknown_field1: 1\n"
            + "unknown_field2: 2\n"
            + "[unknown_extension]: 12345\n"
            + "unknown_field3: 3\n");
  }

  @Test
  public void testParseUnknownExtensionWithAnyMessage() throws Exception {
    assertParseSuccessWithUnknownExtensions(
        "[unknown_extension]: { "
            + "  any_value { "
            + "    [type.googleapis.com/proto2_unittest.OneString] { "
            + "      data: 123 "
            + "    } "
            + " } "
            + "}");
  }

  // See additional coverage in testOneofOverwriteForbidden and testMapOverwriteForbidden.
  @Test
  public void testParseNonRepeatedFields() throws Exception {
    assertParseSuccessWithOverwriteForbidden("repeated_int32: 1\nrepeated_int32: 2\n");
    assertParseSuccessWithOverwriteForbidden("RepeatedGroup { a: 1 }\nRepeatedGroup { a: 2 }\n");
    assertParseSuccessWithOverwriteForbidden(
        "repeated_nested_message { bb: 1 }\nrepeated_nested_message { bb: 2 }\n");

    assertParseErrorWithOverwriteForbidden(
        "3:15: Non-repeated field "
            + "\"proto2_unittest.TestAllTypes.optional_int32\" "
            + "cannot be overwritten.",
        "optional_int32: 1\noptional_bool: true\noptional_int32: 1\n");
    assertParseErrorWithOverwriteForbidden(
        "2:1: Non-repeated field "
            + "\"proto2_unittest.TestAllTypes.optionalgroup\" "
            + "cannot be overwritten.",
        "OptionalGroup { a: 1 }\nOptionalGroup { }\n");
    assertParseErrorWithOverwriteForbidden(
        "2:1: Non-repeated field "
            + "\"proto2_unittest.TestAllTypes.optional_nested_message\" "
            + "cannot be overwritten.",
        "optional_nested_message { }\noptional_nested_message { bb: 3 }\n");
    assertParseErrorWithOverwriteForbidden(
        "2:14: Non-repeated field "
            + "\"proto2_unittest.TestAllTypes.default_int32\" "
            + "cannot be overwritten.",
        "default_int32: 41\n"
            + // the default value
            "default_int32: 41\n");
    assertParseErrorWithOverwriteForbidden(
        "2:15: Non-repeated field "
            + "\"proto2_unittest.TestAllTypes.default_string\" "
            + "cannot be overwritten.",
        "default_string: \"zxcv\"\ndefault_string: \"asdf\"\n");
  }

  @Test
  public void testParseShortRepeatedFormOfRepeatedFields() throws Exception {
    assertParseSuccessWithOverwriteForbidden("repeated_foreign_enum: [FOREIGN_FOO, FOREIGN_BAR]");
    assertParseSuccessWithOverwriteForbidden("repeated_int32: [ 1, 2 ]\n");
    assertParseSuccessWithOverwriteForbidden("RepeatedGroup [{ a: 1 },{ a: 2 }]\n");
    assertParseSuccessWithOverwriteForbidden("repeated_nested_message [{ bb: 1 }, { bb: 2 }]\n");
    // See also testMapShortForm.
  }

  @Test
  public void testParseShortRepeatedFormOfEmptyRepeatedFields() throws Exception {
    assertParseSuccessWithOverwriteForbidden("repeated_foreign_enum: []");
    assertParseSuccessWithOverwriteForbidden("repeated_int32: []\n");
    assertParseSuccessWithOverwriteForbidden("RepeatedGroup []\n");
    assertParseSuccessWithOverwriteForbidden("repeated_nested_message []\n");
    // See also testMapShortFormEmpty.
  }

  @Test
  public void testParseShortRepeatedFormWithTrailingComma() throws Exception {
    assertParseErrorWithOverwriteForbidden(
        "1:38: Expected identifier. Found \']\'", "repeated_foreign_enum: [FOREIGN_FOO, ]\n");
    assertParseErrorWithOverwriteForbidden(
        "1:22: Couldn't parse integer: For input string: \"]\"", "repeated_int32: [ 1, ]\n");
    assertParseErrorWithOverwriteForbidden("1:25: Expected \"{\".", "RepeatedGroup [{ a: 1 },]\n");
    assertParseErrorWithOverwriteForbidden(
        "1:37: Expected \"{\".", "repeated_nested_message [{ bb: 1 }, ]\n");
    // See also testMapShortFormTrailingComma.
  }

  @Test
  public void testParseShortRepeatedFormOfNonRepeatedFields() throws Exception {
    assertParseErrorWithOverwriteForbidden(
        "1:17: Couldn't parse integer: For input string: \"[\"", "optional_int32: [1]\n");
    assertParseErrorWithOverwriteForbidden(
        "1:17: Couldn't parse integer: For input string: \"[\"", "optional_int32: []\n");
  }

  // =======================================================================
  // test delimited

  @Test
  public void testPrintGroupLikeDelimited() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setGroupLike(TestDelimited.GroupLike.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message)).isEqualTo("GroupLike {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeDelimitedExtension() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setExtension(
                UnittestDelimited.groupLikeFileScope,
                GroupLikeFileScope.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("[editions_unittest.grouplikefilescope] {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeNotDelimited() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setLengthprefixed(TestDelimited.LengthPrefixed.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("lengthprefixed {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeMismatchedName() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setNotgrouplike(TestDelimited.GroupLike.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("notgrouplike {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeExtensionMismatchedName() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setExtension(
                UnittestDelimited.notGroupLikeScope, NotGroupLikeScope.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("[editions_unittest.not_group_like_scope] {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeMismatchedScope() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setNotgrouplikescope(NotGroupLikeScope.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("notgrouplikescope {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeExtensionMismatchedScope() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setExtension(
                UnittestDelimited.grouplike, TestDelimited.GroupLike.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("[editions_unittest.grouplike] {\n  a: 1\n}\n");
  }

  @Test
  public void testPrintGroupLikeMismatchedFile() throws Exception {
    TestDelimited message =
        TestDelimited.newBuilder()
            .setMessageimport(MessageImport.newBuilder().setA(1).build())
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("messageimport {\n  a: 1\n}\n");
  }

  @Test
  public void testParseDelimitedGroupLikeType() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    TextFormat.merge("GroupLike { a: 1 }", message);
    assertThat(message.build())
        .isEqualTo(
            TestDelimited.newBuilder()
                .setGroupLike(TestDelimited.GroupLike.newBuilder().setA(1).build())
                .build());
  }

  @Test
  public void testParseDelimitedGroupLikeField() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    TextFormat.merge("grouplike { a: 2 }", message);
    assertThat(message.build())
        .isEqualTo(
            TestDelimited.newBuilder()
                .setGroupLike(TestDelimited.GroupLike.newBuilder().setA(2).build())
                .build());
  }

  @Test
  public void testParseDelimitedGroupLikeExtension() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    registry.add(UnittestDelimited.grouplike);
    TextFormat.merge("[editions_unittest.grouplike] { a: 2 }", registry, message);
    assertThat(message.build())
        .isEqualTo(
            TestDelimited.newBuilder()
                .setExtension(
                    UnittestDelimited.grouplike,
                    TestDelimited.GroupLike.newBuilder().setA(2).build())
                .build());
  }

  @Test
  public void testParseDelimitedGroupLikeInvalid() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    try {
      TextFormat.merge("GROUPlike { a: 3 }", message);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "1:1: Input contains unknown fields and/or extensions:\n"
                  + "1:1:\teditions_unittest.TestDelimited.GROUPlike");
    }
  }

  @Test
  public void testParseDelimitedGroupLikeInvalidExtension() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    registry.add(UnittestDelimited.grouplike);
    try {
      TextFormat.merge("[editions_unittest.GroupLike] { a: 2 }", registry, message);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "1:20: Input contains unknown fields and/or extensions:\n"
                  + "1:20:\teditions_unittest.TestDelimited.[editions_unittest.GroupLike]");
    }
  }

  @Test
  public void testParseDelimited() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    TextFormat.merge("notgrouplike { b: 3 }", message);
    assertThat(message.build())
        .isEqualTo(
            TestDelimited.newBuilder()
                .setNotgrouplike(TestDelimited.GroupLike.newBuilder().setB(3).build())
                .build());
  }

  @Test
  public void testParseDelimitedInvalid() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    try {
      TextFormat.merge("NotGroupLike { a: 3 }", message);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "1:1: Input contains unknown fields and/or extensions:\n"
                  + "1:1:\teditions_unittest.TestDelimited.NotGroupLike");
    }
  }

  @Test
  public void testParseDelimitedInvalidScope() throws Exception {
    TestDelimited.Builder message = TestDelimited.newBuilder();
    try {
      TextFormat.merge("NotGroupLikeScope { a: 3 }", message);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "1:1: Input contains unknown fields and/or extensions:\n"
                  + "1:1:\teditions_unittest.TestDelimited.NotGroupLikeScope");
    }
  }

  // =======================================================================
  // test oneof

  @Test
  public void testOneofTextFormat() throws Exception {
    TestOneof2.Builder builder = TestOneof2.newBuilder();
    TestUtil.setOneof(builder);
    TestOneof2 message = builder.build();
    TestOneof2.Builder dest = TestOneof2.newBuilder();
    TextFormat.merge(TextFormat.printer().escapingNonAscii(false).printToString(message), dest);
    TestUtil.assertOneofSet(dest.build());
  }

  @Test
  public void testOneofOverwriteForbidden() throws Exception {
    String input = "foo_string: \"stringvalue\" foo_int: 123";
    TestOneof2.Builder builder = TestOneof2.newBuilder();
    try {
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(input, TestUtil.getFullExtensionRegistry(), builder);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e)
          .hasMessageThat()
          .isEqualTo(
              "1:34: Field \"proto2_unittest.TestOneof2.foo_int\""
                  + " is specified along with field \"proto2_unittest.TestOneof2.foo_string\","
                  + " another member of oneof \"foo\".");
    }
  }

  @Test
  public void testOneofOverwriteAllowed() throws Exception {
    String input = "foo_string: \"stringvalue\" foo_int: 123";
    TestOneof2.Builder builder = TestOneof2.newBuilder();
    DEFAULT_PARSER.merge(input, TestUtil.getFullExtensionRegistry(), builder);
    // Only the last value sticks.
    TestOneof2 oneof = builder.build();
    assertThat(oneof.hasFooString()).isFalse();
    assertThat(oneof.hasFooInt()).isTrue();
  }

  // =======================================================================
  // test map

  @Test
  public void testMapTextFormat() throws Exception {
    TestMap message =
        TestMap.newBuilder()
            .putInt32ToStringField(10, "apple")
            .putInt32ToStringField(20, "banana")
            .putInt32ToStringField(30, "cherry")
            .build();
    String text = TextFormat.printer().escapingNonAscii(false).printToString(message);
    {
      TestMap.Builder dest = TestMap.newBuilder();
      TextFormat.merge(text, dest);
      assertThat(dest.build()).isEqualTo(message);
    }
    {
      TestMap.Builder dest = TestMap.newBuilder();
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, dest);
      assertThat(dest.build()).isEqualTo(message);
    }
  }

  @Test
  public void testMapDuplicateKeys() throws Exception {
    String input =
        "int32_to_int32_field: {\n"
            + "  key: 1\n"
            + "  value: 1\n"
            + "}\n"
            + "int32_to_int32_field: {\n"
            + "  key: -2147483647\n"
            + "  value: 5\n"
            + "}\n"
            + "int32_to_int32_field: {\n"
            + "  key: 1\n"
            + "  value: -1\n"
            + "}\n";
    TestMap msg = TextFormat.parse(input, TestMap.class);
    int i1 = msg.getInt32ToInt32FieldMap().get(1);
    TestMap msg2 = TextFormat.parse(TextFormat.printer().printToString(msg), TestMap.class);
    int i2 = msg2.getInt32ToInt32FieldMap().get(1);
    assertThat(i1).isEqualTo(i2);
  }

  @Test
  public void testMapShortForm() throws Exception {
    String text =
        "string_to_int32_field [{ key: 'x' value: 10 }, { key: 'y' value: 20 }]\n"
            + "int32_to_message_field "
            + "[{ key: 1 value { value: 100 } }, { key: 2 value: { value: 200 } }]\n";
    TestMap.Builder dest = TestMap.newBuilder();
    PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, dest);
    TestMap message = dest.build();
    assertThat(message.getStringToInt32FieldMap()).hasSize(2);
    assertThat(message.getInt32ToMessageFieldMap()).hasSize(2);
    assertThat(message.getStringToInt32FieldMap().get("x").intValue()).isEqualTo(10);
    assertThat(message.getInt32ToMessageFieldMap().get(2).getValue()).isEqualTo(200);
  }

  @Test
  public void testMapShortFormEmpty() throws Exception {
    String text = "string_to_int32_field []\nint32_to_message_field: []\n";
    TestMap.Builder dest = TestMap.newBuilder();
    PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, dest);
    TestMap message = dest.build();
    assertThat(message.getStringToInt32FieldMap()).isEmpty();
    assertThat(message.getInt32ToMessageFieldMap()).isEmpty();
  }

  @Test
  public void testMapShortFormTrailingComma() throws Exception {
    String text = "string_to_int32_field [{ key: 'x' value: 10 }, ]\n";
    TestMap.Builder dest = TestMap.newBuilder();
    try {
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, dest);
      assertWithMessage("Expected parse exception.").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().isEqualTo("1:48: Expected \"{\".");
    }
  }

  @Test
  public void testMapOverwrite() throws Exception {
    String text =
        "int32_to_int32_field { key: 1 value: 10 }\n"
            + "int32_to_int32_field { key: 2 value: 20 }\n"
            + "int32_to_int32_field { key: 1 value: 30 }\n";

    {
      // With default parser, last value set for the key holds.
      TestMap.Builder builder = TestMap.newBuilder();
      DEFAULT_PARSER.merge(text, builder);
      TestMap map = builder.build();
      assertThat(map.getInt32ToInt32FieldMap()).hasSize(2);
      assertThat(map.getInt32ToInt32FieldMap().get(1).intValue()).isEqualTo(30);
    }

    {
      // With overwrite forbidden, same behavior.
      // TODO: Expect parse exception here.
      TestMap.Builder builder = TestMap.newBuilder();
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, builder);
      TestMap map = builder.build();
      assertThat(map.getInt32ToInt32FieldMap()).hasSize(2);
      assertThat(map.getInt32ToInt32FieldMap().get(1).intValue()).isEqualTo(30);
    }

    {
      // With overwrite forbidden and a dynamic message, same behavior.
      // TODO: Expect parse exception here.
      Message.Builder builder = DynamicMessage.newBuilder(TestMap.getDescriptor());
      PARSER_WITH_OVERWRITE_FORBIDDEN.merge(text, builder);
      TestMap map =
          TestMap.parseFrom(
              builder.build().toByteString(), ExtensionRegistryLite.getEmptyRegistry());
      assertThat(map.getInt32ToInt32FieldMap()).hasSize(2);
      assertThat(map.getInt32ToInt32FieldMap().get(1).intValue()).isEqualTo(30);
    }
  }

  @Test
  public void testMapDynamicMessage() throws Exception {
    TestMap message =
        TestMap.newBuilder()
            .putInt32ToStringField(30, "cherry")
            .putInt32ToStringField(10, "apple")
            .putInt32ToStringField(20, "banana")
            .build();
    DynamicMessage dynamic =
        DynamicMessage.parseFrom(
            TestMap.getDescriptor(), message.toByteString(), ExtensionRegistry.getEmptyRegistry());
    assertThat(TextFormat.printer().printToString(dynamic))
        .isEqualTo(TextFormat.printer().printToString(message));
  }

  @Test
  public void testMapKeyAdapterComparison() throws Exception {
    FieldDescriptor int32ToStringField =
        TestMap.getDescriptor().findFieldByNumber(TestMap.INT32_TO_STRING_FIELD_FIELD_NUMBER);
    TestMap map =
        TestMap.newBuilder()
            .putInt32ToStringField(10, "apple")
            .putInt32ToStringField(20, "banana")
            .build();
    TextFormat.Printer.MapEntryAdapter nullEntry =
        new TextFormat.Printer.MapEntryAdapter(null, int32ToStringField);
    TextFormat.Printer.MapEntryAdapter entry1 =
        new TextFormat.Printer.MapEntryAdapter(
            map.getRepeatedField(int32ToStringField, 0), int32ToStringField);
    TextFormat.Printer.MapEntryAdapter entry2 =
        new TextFormat.Printer.MapEntryAdapter(
            map.getRepeatedField(int32ToStringField, 1), int32ToStringField);
    assertThat(nullEntry).isEquivalentAccordingToCompareTo(nullEntry);
    assertThat(entry1).isEquivalentAccordingToCompareTo(entry1);
    assertThat(entry2).isEquivalentAccordingToCompareTo(entry2);
    assertThat(nullEntry).isLessThan(entry1);
    assertThat(entry1).isGreaterThan(nullEntry);
    assertThat(nullEntry).isLessThan(entry2);
    assertThat(entry2).isGreaterThan(nullEntry);
    assertThat(entry1).isLessThan(entry2);
    assertThat(entry2).isGreaterThan(entry1);
  }

  @Test
  public void testMapKeyAdapterComparisonInvalidType() throws Exception {
    TextFormat.Printer.MapEntryAdapter invalidEntry =
        new TextFormat.Printer.MapEntryAdapter(
            TestOneof2.NestedMessage.getDefaultInstance(),
            TestOneof2.getDescriptor().findFieldByNumber(TestOneof2.FOO_MESSAGE_FIELD_NUMBER));
    assertThat(invalidEntry).isEquivalentAccordingToCompareTo(invalidEntry);
  }

  // =======================================================================
  // test location information

  @Test
  public void testParseInfoTreeBuilding() throws Exception {
    TestAllTypes.Builder builder = TestAllTypes.newBuilder();

    Descriptor descriptor = TestAllTypes.getDescriptor();
    TextFormatParseInfoTree.Builder treeBuilder = TextFormatParseInfoTree.builder();
    // Set to allow unknown fields
    TextFormat.Parser parser =
        TextFormat.Parser.newBuilder()
            .setAllowUnknownFields(true)
            .setParseInfoTreeBuilder(treeBuilder)
            .build();

    final String stringData =
        "optional_int32: 1\n"
            + "optional_int64: 2\n"
            + "  optional_double: 2.4\n"
            + "repeated_int32: 5\n"
            + "repeated_int32: 10\n"
            + "optional_nested_message <\n"
            + "  bb: 78\n"
            + ">\n"
            + "repeated_nested_message <\n"
            + "  bb: 79\n"
            + ">\n"
            + "repeated_nested_message <\n"
            + "  bb: 80\n"
            + ">";

    parser.merge(stringData, builder);
    TextFormatParseInfoTree tree = treeBuilder.build();

    // Verify that the tree has the correct positions.
    assertLocation(tree, descriptor, "optional_int32", 0, 0, 0);
    assertLocation(tree, descriptor, "optional_int64", 0, 1, 0);
    assertLocation(tree, descriptor, "optional_double", 0, 2, 2);

    assertLocation(tree, descriptor, "repeated_int32", 0, 3, 0);
    assertLocation(tree, descriptor, "repeated_int32", 1, 4, 0);

    assertLocation(tree, descriptor, "optional_nested_message", 0, 5, 0);
    assertLocation(tree, descriptor, "repeated_nested_message", 0, 8, 0);
    assertLocation(tree, descriptor, "repeated_nested_message", 1, 11, 0);

    // Check for fields not set. For an invalid field, the location returned should be -1, -1.
    assertLocation(tree, descriptor, "repeated_int64", 0, -1, -1);
    assertLocation(tree, descriptor, "repeated_int32", 6, -1, -1);

    // Verify inside the nested message.
    FieldDescriptor nestedField = descriptor.findFieldByName("optional_nested_message");

    TextFormatParseInfoTree nestedTree = tree.getNestedTrees(nestedField).get(0);
    assertLocation(nestedTree, nestedField.getMessageType(), "bb", 0, 6, 2);

    // Verify inside another nested message.
    nestedField = descriptor.findFieldByName("repeated_nested_message");
    nestedTree = tree.getNestedTrees(nestedField).get(0);
    assertLocation(nestedTree, nestedField.getMessageType(), "bb", 0, 9, 2);

    nestedTree = tree.getNestedTrees(nestedField).get(1);
    assertLocation(nestedTree, nestedField.getMessageType(), "bb", 0, 12, 2);

    // Verify a NULL tree for an unknown nested field.
    try {
      tree.getNestedTree(nestedField, 2);
      assertWithMessage("unknown nested field should throw").fail();
    } catch (IllegalArgumentException unused) {
      // pass
    }
  }

  @SuppressWarnings("LenientFormatStringValidation")
  private void assertLocation(
      TextFormatParseInfoTree tree,
      final Descriptor descriptor,
      final String fieldName,
      int index,
      int line,
      int column) {
    List<TextFormatParseLocation> locs = tree.getLocations(descriptor.findFieldByName(fieldName));
    if (index < locs.size()) {
      TextFormatParseLocation location = locs.get(index);
      TextFormatParseLocation expected = TextFormatParseLocation.create(line, column);
      assertThat(location).isEqualTo(expected);
    } else if (line != -1 && column != -1) {
      // Expected 0 args, but got 3.
      assertWithMessage(
              "Tree/descriptor/fieldname did not contain index %d, line %d column %d expected",
              index, line, column)
          .fail();
    }
  }

  @Test
  public void testSortMapFields() throws Exception {
    TestMap message =
        TestMap.newBuilder()
            .putStringToInt32Field("cherry", 30)
            .putStringToInt32Field("banana", 20)
            .putStringToInt32Field("apple", 10)
            .putInt32ToStringField(30, "cherry")
            .putInt32ToStringField(20, "banana")
            .putInt32ToStringField(10, "apple")
            .build();
    String text =
        "int32_to_string_field {\n"
            + "  key: 10\n"
            + "  value: \"apple\"\n"
            + "}\n"
            + "int32_to_string_field {\n"
            + "  key: 20\n"
            + "  value: \"banana\"\n"
            + "}\n"
            + "int32_to_string_field {\n"
            + "  key: 30\n"
            + "  value: \"cherry\"\n"
            + "}\n"
            + "string_to_int32_field {\n"
            + "  key: \"apple\"\n"
            + "  value: 10\n"
            + "}\n"
            + "string_to_int32_field {\n"
            + "  key: \"banana\"\n"
            + "  value: 20\n"
            + "}\n"
            + "string_to_int32_field {\n"
            + "  key: \"cherry\"\n"
            + "  value: 30\n"
            + "}\n";
    assertThat(TextFormat.printer().printToString(message)).isEqualTo(text);
  }

  @Test
  public void testPreservesFloatingPointNegative0() throws Exception {
    proto3_unittest.UnittestProto3.TestAllTypes message =
        proto3_unittest.UnittestProto3.TestAllTypes.newBuilder()
            .setOptionalFloat(-0.0f)
            .setOptionalDouble(-0.0)
            .build();
    assertThat(TextFormat.printer().printToString(message))
        .isEqualTo("optional_float: -0.0\noptional_double: -0.0\n");
  }

  private TestRecursiveMessage makeRecursiveMessage(int depth) {
    if (depth == 0) {
      return TestRecursiveMessage.newBuilder().setI(5).build();
    } else {
      return TestRecursiveMessage.newBuilder().setA(makeRecursiveMessage(depth - 1)).build();
    }
  }

  @Test
  public void testDefaultRecursionLimit() throws Exception {
    String depth100 = TextFormat.printer().printToString(makeRecursiveMessage(100));
    String depth101 = TextFormat.printer().printToString(makeRecursiveMessage(101));
    TextFormat.parse(depth100, TestRecursiveMessage.class);
    try {
      TextFormat.parse(depth101, TestRecursiveMessage.class);
      assertWithMessage("Parsing deep message should have failed").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().contains("too deep");
    }
  }

  @Test
  public void testRecursionLimitWithUnknownFields() throws Exception {
    TextFormat.Parser parser =
        TextFormat.Parser.newBuilder().setAllowUnknownFields(true).setRecursionLimit(2).build();
    TestRecursiveMessage.Builder depth2 = TestRecursiveMessage.newBuilder();
    parser.merge("u { u { i: 0 } }", depth2);
    try {
      TestRecursiveMessage.Builder depth3 = TestRecursiveMessage.newBuilder();
      parser.merge("u { u { u { } } }", depth3);
      assertWithMessage("Parsing deep message should have failed").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().contains("too deep");
    }
  }

  @Test
  public void testRecursionLimitWithKnownAndUnknownFields() throws Exception {
    TextFormat.Parser parser =
        TextFormat.Parser.newBuilder().setAllowUnknownFields(true).setRecursionLimit(2).build();
    TestRecursiveMessage.Builder depth2 = TestRecursiveMessage.newBuilder();
    parser.merge("a { u { i: 0 } }", depth2);
    try {
      TestRecursiveMessage.Builder depth3 = TestRecursiveMessage.newBuilder();
      parser.merge("a { u { u { } } }", depth3);
      assertWithMessage("Parsing deep message should have failed").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().contains("too deep");
    }
  }

  @Test
  public void testRecursionLimitWithAny() throws Exception {
    TextFormat.Parser parser =
        TextFormat.Parser.newBuilder()
            .setRecursionLimit(2)
            .setTypeRegistry(TypeRegistry.newBuilder().add(TestAllTypes.getDescriptor()).build())
            .build();
    TestAny.Builder depth2 = TestAny.newBuilder();
    parser.merge(
        "value { [type.googleapis.com/proto2_unittest.TestAllTypes] { optional_int32: 1 } }",
        depth2);
    try {
      TestAny.Builder depth3 = TestAny.newBuilder();
      parser.merge(
          "value { [type.googleapis.com/proto2_unittest.TestAllTypes] { optional_nested_message {"
              + "} } }",
          depth3);
      assertWithMessage("Parsing deep message should have failed").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().contains("too deep");
    }
  }

  @Test
  public void testRecursionLimitWithTopLevelAny() throws Exception {
    TextFormat.Parser parser =
        TextFormat.Parser.newBuilder()
            .setRecursionLimit(2)
            .setTypeRegistry(
                TypeRegistry.newBuilder().add(TestRecursiveMessage.getDescriptor()).build())
            .build();
    Any.Builder depth2 = Any.newBuilder();
    parser.merge(
        "[type.googleapis.com/proto2_unittest.TestRecursiveMessage] { a { i: 0 } }", depth2);
    try {
      Any.Builder depth3 = Any.newBuilder();
      parser.merge(
          "[type.googleapis.com/proto2_unittest.TestRecursiveMessage] { a { a { i: 0 } } }",
          depth3);
      assertWithMessage("Parsing deep message should have failed").fail();
    } catch (TextFormat.ParseException e) {
      assertThat(e).hasMessageThat().contains("too deep");
    }
  }

  private static UnknownFieldSet makeNestedUnknownLengthDelimited(int depth) {
    UnknownFieldSet current =
        UnknownFieldSet.newBuilder()
            .addField(1, UnknownFieldSet.Field.newBuilder().addVarint(42L).build())
            .build();
    for (int i = 0; i < depth; i++) {
      current =
          UnknownFieldSet.newBuilder()
              .addField(
                  1,
                  UnknownFieldSet.Field.newBuilder()
                      .addLengthDelimited(current.toByteString())
                      .build())
              .build();
    }
    return current;
  }

  @Test
  public void testPrintUnknownFieldsRecursionLimit() throws Exception {
    // 10 nested length-delimited unknown fields are unpacked as embedded messages.
    UnknownFieldSet depth10 = makeNestedUnknownLengthDelimited(10);
    String printedDepth10 = TextFormat.printer().printToString(depth10);
    assertThat(printedDepth10).contains("1: 42");
    assertThat(printedDepth10).doesNotContain("\"");

    // The 11th nested length-delimited unknown field is printed as an escaped byte string.
    UnknownFieldSet depth11 = makeNestedUnknownLengthDelimited(11);
    String printedDepth11 = TextFormat.printer().printToString(depth11);
    assertThat(printedDepth11).doesNotContain("1: 42");
    assertThat(printedDepth11).contains("\"\\b*\"");

    // Also verify when printing a Message containing deep unknown fields.
    TestEmptyMessage messageWithDeepUnknowns =
        TestEmptyMessage.newBuilder()
            .setUnknownFields(makeNestedUnknownLengthDelimited(11))
            .build();
    String printedMsg = TextFormat.printer().printToString(messageWithDeepUnknowns);
    assertThat(printedMsg).doesNotContain("1: 42");
    assertThat(printedMsg).contains("\"\\b*\"");
  }

  @Test
  public void testPrintUnknownFieldValueRecursionLimit() throws Exception {
    int tag = WireFormat.makeTag(1, WireFormat.WIRETYPE_LENGTH_DELIMITED);

    StringBuilder depth10 = new StringBuilder();
    TextFormat.printUnknownFieldValue(
        tag, makeNestedUnknownLengthDelimited(9).toByteString(), depth10);
    assertThat(depth10.toString()).contains("1: 42");
    assertThat(depth10.toString()).doesNotContain("\"");

    StringBuilder depth11 = new StringBuilder();
    TextFormat.printUnknownFieldValue(
        tag, makeNestedUnknownLengthDelimited(10).toByteString(), depth11);
    assertThat(depth11.toString()).doesNotContain("1: 42");
    assertThat(depth11.toString()).contains("\"\\b*\"");
  }

  @Test
  public void testPrintUnknownLengthDelimitedWithStrayEndGroupPrintsAsString() throws Exception {
    // Field 1 varint 1, followed by an END_GROUP tag for field 1 with no matching START_GROUP.
    // This is not a valid embedded message, so it must be printed as a string rather than as a
    // truncated embedded message.
    ByteString bytes = ByteString.copyFrom(new byte[] {0x08, 0x01, 0x0c});
    UnknownFieldSet fields =
        UnknownFieldSet.newBuilder()
            .addField(1, UnknownFieldSet.Field.newBuilder().addLengthDelimited(bytes).build())
            .build();

    assertThat(TextFormat.printer().printToString(fields)).isEqualTo("1: \"\\b\\001\\f\"\n");
  }

  @Test
  public void testPrintUnknownGroupsConsumeRecursionBudget() throws Exception {
    // Groups and length-delimited fields share the same recursion budget.
    String printedDepth10 = TextFormat.printer().printToString(makeNestedUnknownGroups(9));
    assertThat(printedDepth10).contains("1: 42");
    assertThat(printedDepth10).doesNotContain("\"");

    String printedDepth11 = TextFormat.printer().printToString(makeNestedUnknownGroups(10));
    assertThat(printedDepth11).doesNotContain("1: 42");
    assertThat(printedDepth11).contains("\"\\b*\"");

    // Groups beyond the budget are still printed structurally (they're already parsed).
    String printedDeepGroups = TextFormat.printer().printToString(makeNestedUnknownGroups(20));
    assertThat(printedDeepGroups).contains("\"\\b*\"");
  }

  @Test
  public void testPrintUnknownLengthDelimitedNestedGroupsRecursionLimit() throws Exception {
    int tag = WireFormat.makeTag(1, WireFormat.WIRETYPE_LENGTH_DELIMITED);
    StringBuilder groups9 = new StringBuilder();
    TextFormat.printUnknownFieldValue(tag, makeNestedUnknownGroups(9).toByteString(), groups9);
    assertThat(groups9.toString()).startsWith("{");

    StringBuilder groups10 = new StringBuilder();
    TextFormat.printUnknownFieldValue(tag, makeNestedUnknownGroups(10).toByteString(), groups10);
    assertThat(groups10.toString()).doesNotContain("{");
  }

  /**
   * Returns {@code depth} nested unknown groups wrapping a length-delimited field which contains an
   * embedded message {@code 1: 42}.
   */
  private static UnknownFieldSet makeNestedUnknownGroups(int depth) {
    UnknownFieldSet current = makeNestedUnknownLengthDelimited(1);
    for (int i = 0; i < depth; i++) {
      current =
          UnknownFieldSet.newBuilder()
              .addField(1, UnknownFieldSet.Field.newBuilder().addGroup(current).build())
              .build();
    }
    return current;
  }

  @Test
  public void testPrintNestedAnyRecursionLimit() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();

    String printedDepth100 = printer.printToString(makeNestedAny(100));
    String printedDepth101 = printer.printToString(makeNestedAny(101));

    assertThat(printedDepth100).contains("optional_int32: 42");
    assertThat(printedDepth100).doesNotContain("type_url:");
    assertThat(printedDepth101).doesNotContain("optional_int32: 42");
    assertThat(printedDepth101)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"");
    assertThat(printedDepth101).contains("value: \"\\b*\"");
  }

  @Test
  public void testPrintAnyRecursionLimitCountsOuterMessageFields() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();
    // TestAny.value consumes 1 level of the 100-level total budget.
    TestAny wrappedDepth99 = TestAny.newBuilder().setValue(makeNestedAny(99)).build();
    TestAny wrappedDepth100 = TestAny.newBuilder().setValue(makeNestedAny(100)).build();

    String printedWrapped99 = printer.printToString(wrappedDepth99);
    String printedWrapped100 = printer.printToString(wrappedDepth100);

    assertThat(printedWrapped99).contains("optional_int32: 42");
    assertThat(printedWrapped99).doesNotContain("type_url:");
    assertThat(printedWrapped100).doesNotContain("optional_int32: 42");
    assertThat(printedWrapped100).contains("value: \"\\b*\"");
  }

  @Test
  public void testPrintFieldAnyRecursionLimit() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();
    // printFieldToString emits the outer "value { ... }" wrapper, consuming 1 level.
    FieldDescriptor valueField = TestAny.getDescriptor().findFieldByName("value");

    String printedField99 = printer.printFieldToString(valueField, makeNestedAny(99));
    String printedField100 = printer.printFieldToString(valueField, makeNestedAny(100));

    assertThat(printedField99).contains("optional_int32: 42");
    assertThat(printedField99).doesNotContain("type_url:");
    assertThat(printedField100).doesNotContain("optional_int32: 42");
    assertThat(printedField100).contains("value: \"\\b*\"");
  }

  @Test
  public void testPrintFieldValueAnyRecursionLimit() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();
    // printFieldValue prints the field value directly without an outer field wrapper.
    FieldDescriptor valueField = TestAny.getDescriptor().findFieldByName("value");
    StringBuilder printedFieldValue100 = new StringBuilder();
    StringBuilder printedFieldValue101 = new StringBuilder();

    printer.printFieldValue(valueField, makeNestedAny(100), printedFieldValue100);
    printer.printFieldValue(valueField, makeNestedAny(101), printedFieldValue101);

    assertThat(printedFieldValue100.toString()).contains("optional_int32: 42");
    assertThat(printedFieldValue100.toString()).doesNotContain("type_url:");
    assertThat(printedFieldValue101.toString()).doesNotContain("optional_int32: 42");
    assertThat(printedFieldValue101.toString()).contains("value: \"\\b*\"");
  }

  @Test
  public void testUsingRecursionLimitEdgeValues() throws Exception {
    TypeRegistry registry =
        TypeRegistry.newBuilder()
            .add(Any.getDescriptor())
            .add(TestAllTypes.getDescriptor())
            .build();
    TextFormat.Printer printer =
        TextFormat.printer().usingRecursionLimit(0).usingTypeRegistry(registry);

    String printedLimit0 = printer.printToString(makeNestedAny(1));

    assertThat(printedLimit0).doesNotContain("optional_int32: 42");
    assertThat(printedLimit0).contains("value: \"\\b*\"");
    assertThrows(IllegalArgumentException.class, () -> printer.usingRecursionLimit(-1));
  }

  @Test
  public void testPrintAnyPayloadSubmessagesShareRecursionLimit() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();
    // 1 Any + 99 nested submessages = 100 total levels; 1 Any + 100 nested submessages = 101.
    Any depth100 = Any.pack(makeRecursiveMessage(99));
    Any depth101 = Any.pack(makeRecursiveMessage(100));

    String printedDepth100 = printer.printToString(depth100);
    String printedDepth101 = printer.printToString(depth101);

    assertThat(printedDepth100).contains("i: 5");
    assertThat(printedDepth100).doesNotContain("type_url:");
    assertThat(printedDepth101).doesNotContain("i: 5");
    assertThat(printedDepth101)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestRecursiveMessage\"");
  }

  @Test
  public void testPrintInterleavedAnyAndMessageShareRecursionLimit() throws Exception {
    TextFormat.Printer printer = anyTestPrinter();
    // Each Any -> TestAny.value pair consumes 2 levels, plus 1 for the innermost Any.
    Any alternating49Pairs = makeAlternatingTestAny(49);
    Any alternating50Pairs = makeAlternatingTestAny(50);

    String printed49Pairs = printer.printToString(alternating49Pairs);
    String printed50Pairs = printer.printToString(alternating50Pairs);

    assertThat(printed49Pairs).contains("optional_int32: 42");
    assertThat(printed49Pairs).doesNotContain("type_url:");
    assertThat(printed50Pairs).doesNotContain("optional_int32: 42");
    assertThat(printed50Pairs)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"");
    assertThat(printed50Pairs).contains("value: \"\\b*\"");
  }

  @Test
  public void testPrintMessageUnknownFieldsRespectRemainingRecursionLimit() throws Exception {
    TextFormat.Printer printer = TextFormat.printer();
    TestRecursiveMessage deepUnknownDepth99 =
        makeRecursiveMessageWithLeafUnknowns(99, makeNestedUnknownLengthDelimited(1));
    TestRecursiveMessage deepUnknownDepth100 =
        makeRecursiveMessageWithLeafUnknowns(100, makeNestedUnknownLengthDelimited(1));

    String printedUnknown99 = printer.printToString(deepUnknownDepth99);
    String printedUnknown100 = printer.printToString(deepUnknownDepth100);

    assertThat(printedUnknown99).contains("1: 42");
    assertThat(printedUnknown99).doesNotContain("\"");
    assertThat(printedUnknown100).doesNotContain("1: 42");
    assertThat(printedUnknown100).contains("\"\\b*\"");
  }

  @Test
  public void testPrintUnknownFieldsCappedByPrinterRecursionLimit() throws Exception {
    TextFormat.Printer shallowPrinter = TextFormat.printer().usingRecursionLimit(5);

    String printedDepth5 = shallowPrinter.printToString(makeNestedUnknownLengthDelimited(5));
    String printedDepth6 = shallowPrinter.printToString(makeNestedUnknownLengthDelimited(6));

    assertThat(printedDepth5).contains("1: 42");
    assertThat(printedDepth5).doesNotContain("\"");
    assertThat(printedDepth6).doesNotContain("1: 42");
    assertThat(printedDepth6).contains("\"\\b*\"");
  }

  @Test
  public void testPrintAnyWithStrayEndGroupPrintsAsRawFields() throws Exception {
    // Field 1 varint 1, followed by an END_GROUP tag for field 1 with no matching START_GROUP.
    ByteString malformedBytes = ByteString.copyFrom(new byte[] {0x08, 0x01, 0x0c});
    Any any =
        Any.newBuilder()
            .setTypeUrl("type.googleapis.com/" + TestAllTypes.getDescriptor().getFullName())
            .setValue(malformedBytes)
            .build();
    TextFormat.Printer printer = anyTestPrinter();

    assertThat(printer.printToString(any))
        .isEqualTo(
            "type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"\n"
                + "value: \"\\b\\001\\f\"\n");
  }

  @Test
  public void testPrintRecursionLimitFailDefaultLimitSymmetricWithParse() throws Exception {
    TextFormat.Printer printer =
        TextFormat.printer().usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);

    // Depth 100 succeeds and round-trips through TextFormat.parse (default limit 100).
    TestRecursiveMessage depth100Msg = makeRecursiveMessage(100);
    String printed100 = printer.printToString(depth100Msg);
    assertThat(TextFormat.parse(printed100, TestRecursiveMessage.class)).isEqualTo(depth100Msg);
    StringBuilder appendable100 = new StringBuilder();
    printer.print(depth100Msg, appendable100);
    assertThat(appendable100.toString()).isEqualTo(printed100);

    // Depth 101 fails with checked RecursionLimitExceededException on print() and unchecked
    // InvalidProtobufRuntimeException wrapping RecursionLimitExceededException on printToString().
    TestRecursiveMessage depth101Msg = makeRecursiveMessage(101);
    RecursionLimitExceededException checked =
        assertThrows(
            RecursionLimitExceededException.class,
            () -> printer.print(depth101Msg, new StringBuilder()));
    assertThat(checked).hasMessageThat().contains("more than 100 levels deep");

    InvalidProtobufRuntimeException unchecked =
        assertThrows(
            InvalidProtobufRuntimeException.class, () -> printer.printToString(depth101Msg));
    assertThat(unchecked).hasCauseThat().isInstanceOf(RecursionLimitExceededException.class);
    assertThat(unchecked).hasMessageThat().contains("more than 100 levels deep");
  }

  @Test
  public void testPrintRecursionLimitFailCustomLimits() throws Exception {
    // Limit 0 allows scalar-only messages and rejects any nested message.
    TextFormat.Printer limit0 =
        TextFormat.printer()
            .usingRecursionLimit(0)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    assertThat(limit0.printToString(makeRecursiveMessage(0))).isEqualTo("i: 5\n");
    assertThrows(
        InvalidProtobufRuntimeException.class, () -> limit0.printToString(makeRecursiveMessage(1)));

    // Limit 2 allows depth 2 and rejects depth 3.
    TextFormat.Printer limit2 =
        TextFormat.printer()
            .usingRecursionLimit(2)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    String printed2 = limit2.printToString(makeRecursiveMessage(2));
    TestRecursiveMessage.Builder parsed2 = TestRecursiveMessage.newBuilder();
    TextFormat.Parser.newBuilder().setRecursionLimit(2).build().merge(printed2, parsed2);
    assertThat(parsed2.build()).isEqualTo(makeRecursiveMessage(2));
    assertThrows(
        InvalidProtobufRuntimeException.class, () -> limit2.printToString(makeRecursiveMessage(3)));

    // Fluent option methods preserve both recursionLimit and recursionLimitBehavior.
    TextFormat.Printer chainedLimit2 =
        limit2
            .emittingSingleLine(true)
            .escapingNonAscii(false)
            .usingShortRepeatedPrimitives(true)
            .usingExtensionRegistry(ExtensionRegistry.newInstance());
    assertThat(chainedLimit2.printToString(makeRecursiveMessage(2))).isEqualTo("a { a { i: 5 } }");
    assertThrows(
        InvalidProtobufRuntimeException.class,
        () -> chainedLimit2.printToString(makeRecursiveMessage(3)));

    // Limit 150 allows depth 150 (above default 100) and rejects depth 151.
    TextFormat.Printer limit150 =
        TextFormat.printer()
            .usingRecursionLimit(150)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    TestRecursiveMessage depth150Msg = makeRecursiveMessage(150);
    String printed150 = limit150.printToString(depth150Msg);
    TestRecursiveMessage.Builder parsed150 = TestRecursiveMessage.newBuilder();
    TextFormat.Parser.newBuilder().setRecursionLimit(150).build().merge(printed150, parsed150);
    assertThat(parsed150.build()).isEqualTo(depth150Msg);
    assertThrows(
        InvalidProtobufRuntimeException.class,
        () -> limit150.printToString(makeRecursiveMessage(151)));

    // Explicit limit above 100 also allows Any payloads up to that limit to expand.
    TextFormat.Printer anyLimit150 =
        anyTestPrinter()
            .usingRecursionLimit(150)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    String expandedAny150 = anyLimit150.printToString(Any.pack(makeRecursiveMessage(149)));
    assertThat(expandedAny150).contains("i: 5");
    assertThat(expandedAny150).doesNotContain("type_url:");
    String fallbackAny151 = anyLimit150.printToString(Any.pack(makeRecursiveMessage(150)));
    assertThat(fallbackAny151).doesNotContain("i: 5");
    assertThat(fallbackAny151)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestRecursiveMessage\"");
  }

  @Test
  public void testUsingRecursionLimitBehaviorNullThrows() {
    assertThrows(
        NullPointerException.class, () -> TextFormat.printer().usingRecursionLimitBehavior(null));
  }

  @Test
  public void testPrintRecursionLimitFailFallsBackOnAnyOverflow() throws Exception {
    TextFormat.Printer printer =
        anyTestPrinter().usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);

    // 101 nested Anys do not throw in FAIL mode; the 101st falls back to raw type_url/value.
    String printedNestedAny101 = printer.printToString(makeNestedAny(101));
    assertThat(printedNestedAny101).doesNotContain("optional_int32: 42");
    assertThat(printedNestedAny101)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestAllTypes\"");
    assertThat(printedNestedAny101).contains("value: \"\\b*\"");

    // Verify the fallback output parses back under the default parser limit of 100.
    TypeRegistry registry =
        TypeRegistry.newBuilder()
            .add(Any.getDescriptor())
            .add(TestAllTypes.getDescriptor())
            .build();
    Any.Builder parsedAny = Any.newBuilder();
    TextFormat.Parser.newBuilder()
        .setTypeRegistry(registry)
        .build()
        .merge(printedNestedAny101, parsedAny);
    assertThat(parsedAny.build()).isEqualTo(makeNestedAny(101));

    // Any at depth 0 whose binary payload is depth 100 (total 101) falls back without throwing.
    String printedDeepPayload = printer.printToString(Any.pack(makeRecursiveMessage(100)));
    assertThat(printedDeepPayload).doesNotContain("i: 5");
    assertThat(printedDeepPayload)
        .contains("type_url: \"type.googleapis.com/proto2_unittest.TestRecursiveMessage\"");

    // Outer message + 100 nested Anys (total 101) falls back on the 100th Any without throwing.
    TestAny wrappedDepth100 = TestAny.newBuilder().setValue(makeNestedAny(100)).build();
    String printedWrapped100 = printer.printToString(wrappedDepth100);
    assertThat(printedWrapped100).doesNotContain("optional_int32: 42");
    assertThat(printedWrapped100).contains("value: \"\\b*\"");
  }

  @Test
  public void testPrintRecursionLimitFailMapFields() throws Exception {
    // Map entry is +1 and its MessageValue is +1, for a total depth of 2.
    TestMap mapMessage =
        TestMap.newBuilder()
            .putInt32ToMessageField(1, TestMap.MessageValue.newBuilder().setValue(42).build())
            .build();

    TextFormat.Printer limit2 =
        TextFormat.printer()
            .usingRecursionLimit(2)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    String printed = limit2.printToString(mapMessage);
    TestMap.Builder parsedMap = TestMap.newBuilder();
    TextFormat.Parser.newBuilder().setRecursionLimit(2).build().merge(printed, parsedMap);
    assertThat(parsedMap.build()).isEqualTo(mapMessage);

    TextFormat.Printer limit1 =
        TextFormat.printer()
            .usingRecursionLimit(1)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    assertThrows(InvalidProtobufRuntimeException.class, () -> limit1.printToString(mapMessage));
  }

  @Test
  public void testPrintRecursionLimitFailPrintFieldAndPrintFieldValue() throws Exception {
    FieldDescriptor aField = TestRecursiveMessage.getDescriptor().findFieldByName("a");
    TextFormat.Printer limit1 =
        TextFormat.printer()
            .usingRecursionLimit(1)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);
    TextFormat.Printer limit2 =
        TextFormat.printer()
            .usingRecursionLimit(2)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);

    // printField emits the outer "a { ... }" wrapper (+1) plus child nesting (+1) = 2.
    TestRecursiveMessage depth1 = makeRecursiveMessage(1);
    assertThat(limit2.printFieldToString(aField, depth1)).contains("i: 5");
    assertThrows(
        RecursionLimitExceededException.class,
        () -> limit1.printField(aField, depth1, new StringBuilder()));
    InvalidProtobufRuntimeException unchecked =
        assertThrows(
            InvalidProtobufRuntimeException.class, () -> limit1.printFieldToString(aField, depth1));
    assertThat(unchecked).hasCauseThat().isInstanceOf(RecursionLimitExceededException.class);

    // printFieldValue prints the message directly without the outer field wrapper.
    StringBuilder out = new StringBuilder();
    limit2.printFieldValue(aField, makeRecursiveMessage(2), out);
    assertThat(out.toString()).contains("i: 5");
    assertThrows(
        RecursionLimitExceededException.class,
        () -> limit2.printFieldValue(aField, makeRecursiveMessage(3), new StringBuilder()));
  }

  @Test
  public void testPrintRecursionLimitFailUnknownFields() throws Exception {
    TextFormat.Printer failPrinter =
        TextFormat.printer().usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL);

    // Structural unknown groups up to limit 100 succeed (not capped at the 10-level speculative
    // length-delimited cap).
    assertThat(failPrinter.printToString(makeNestedUnknownGroups(20))).contains("\"\\b*\"");
    assertThat(failPrinter.printToString(makeNestedUnknownGroups(100))).contains("\"\\b*\"");

    // 101 nested structural unknown groups fail in FAIL mode.
    UnknownFieldSet groups101 = makeNestedUnknownGroups(101);
    assertThrows(
        RecursionLimitExceededException.class,
        () -> failPrinter.print(groups101, new StringBuilder()));
    InvalidProtobufRuntimeException unchecked =
        assertThrows(
            InvalidProtobufRuntimeException.class, () -> failPrinter.printToString(groups101));
    assertThat(unchecked).hasCauseThat().isInstanceOf(RecursionLimitExceededException.class);

    // Speculative length-delimited unknown fields fall back to escaped bytes without throwing.
    String printedDelimited11 = failPrinter.printToString(makeNestedUnknownLengthDelimited(11));
    assertThat(printedDelimited11).doesNotContain("1: 42");
    assertThat(printedDelimited11).contains("\"\\b*\"");

    // Leaf length-delimited unknown field at depth 100 falls back to escaped bytes without failing.
    TestRecursiveMessage deepDelimited =
        makeRecursiveMessageWithLeafUnknowns(100, makeNestedUnknownLengthDelimited(1));
    assertThat(failPrinter.printToString(deepDelimited)).contains("\"\\b*\"");

    // Leaf structural unknown group at depth 100 (total 101) fails in FAIL mode.
    TestRecursiveMessage deepGroup =
        makeRecursiveMessageWithLeafUnknowns(100, makeNestedUnknownGroups(1));
    assertThrows(InvalidProtobufRuntimeException.class, () -> failPrinter.printToString(deepGroup));
  }

  @Test
  public void testPrintRecursionLimitContinueWithoutExpansion() throws Exception {
    TextFormat.Printer printer =
        anyTestPrinter()
            .usingRecursionLimitBehavior(RecursionLimitBehavior.CONTINUE_WITHOUT_EXPANSION);

    assertThat(printer.printToString(makeRecursiveMessage(150))).contains("i: 5");
    assertThat(printer.printToString(makeNestedUnknownGroups(105))).contains("\"\\b*\"");

    String printedNestedAny101 = printer.printToString(makeNestedAny(101));
    assertThat(printedNestedAny101).doesNotContain("optional_int32: 42");
    assertThat(printedNestedAny101).contains("value: \"\\b*\"");
  }

  @Test
  public void testDebugAndToStringDoNotFailOnDeepMessages() {
    TestRecursiveMessage deepMsg = makeRecursiveMessage(150);
    UnknownFieldSet deepUnknowns = makeNestedUnknownGroups(105);

    assertThat(DebugFormat.multiline().toString(deepMsg)).contains("i: 5");
    assertThat(DebugFormat.singleLine().toString(deepMsg)).contains("i: 5");
    assertThat(deepMsg.toString()).contains("i: 5");

    String[] debugToString = new String[1];
    ProtobufToStringOutput.callWithDebugFormat(() -> debugToString[0] = deepMsg.toString());
    assertThat(debugToString[0]).contains("i: 5");

    String[] textToString = new String[1];
    ProtobufToStringOutput.callWithTextFormat(() -> textToString[0] = deepMsg.toString());
    assertThat(textToString[0]).contains("i: 5");

    assertThat(deepUnknowns.toString()).contains("\"\\b*\"");
    assertThat(UnredactedDebugFormatForTest.unredactedMultilineString(deepMsg)).contains("i: 5");
    assertThat(UnredactedDebugFormatForTest.unredactedSingleLineString(deepMsg)).contains("i: 5");
    assertThat(UnredactedDebugFormatForTest.unredactedMultilineString(deepUnknowns))
        .contains("\"\\b*\"");
    assertThat(LegacyUnredactedTextFormat.legacyUnredactedMultilineString(deepMsg))
        .contains("i: 5");
    assertThat(LegacyUnredactedTextFormat.legacyUnredactedSingleLineString(deepMsg))
        .contains("i: 5");
  }

  private static TestMessageSet makeNestedMessageSet(int pairs) {
    TestMessageSetExtension1 ext = TestMessageSetExtension1.newBuilder().setI(42).build();
    TestMessageSet current =
        TestMessageSet.newBuilder()
            .setExtension(TestMessageSetExtension1.messageSetExtension, ext)
            .build();
    for (int i = 1; i < pairs; i++) {
      ext = TestMessageSetExtension1.newBuilder().setRecursive(current).build();
      current =
          TestMessageSet.newBuilder()
              .setExtension(TestMessageSetExtension1.messageSetExtension, ext)
              .build();
    }
    return current;
  }

  @Test
  public void testPrintAnyWithNestedMessageSetRespectsRecursionLimit() throws Exception {
    TypeRegistry typeRegistry =
        TypeRegistry.newBuilder().add(TestMessageSet.getDescriptor()).build();
    ExtensionRegistry extensionRegistry = ExtensionRegistry.newInstance();
    extensionRegistry.add(TestMessageSetExtension1.messageSetExtension);

    TextFormat.Printer basePrinter =
        TextFormat.printer()
            .usingTypeRegistry(typeRegistry)
            .usingExtensionRegistry(extensionRegistry);

    // 5 nested MessageSet->Extension1 pairs: 1 (Any) + 1 + 4*2 = 10 levels total (9 inside Any).
    Any nested5 = Any.pack(makeNestedMessageSet(5));
    // With limit 10 (FAIL mode), expands cleanly.
    String expanded5 =
        basePrinter
            .usingRecursionLimit(10)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL)
            .printToString(nested5);
    assertThat(expanded5).contains("i: 42");
    assertThat(expanded5).doesNotContain("type_url:");

    // With limit 9 (FAIL mode), falls back to raw Any without throwing or emitting partial output.
    String fallback5 =
        basePrinter
            .usingRecursionLimit(9)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL)
            .printToString(nested5);
    assertThat(fallback5).doesNotContain("i: 42");
    assertThat(fallback5)
        .contains("type_url: \"type.googleapis.com/proto2_wireformat_unittest.TestMessageSet\"");
    assertThat(fallback5).doesNotContain("[type.googleapis.com/");

    // 60 nested MessageSet->Extension1 pairs = 1 (Any) + 1 + 59*2 = 120 levels (> default 100).
    Any nested60 = Any.pack(makeNestedMessageSet(60));
    // In CONTINUE_WITHOUT_EXPANSION mode at default limit 100, does not bypass limit via lazy
    // parsing.
    String fallback60 =
        basePrinter
            .usingRecursionLimitBehavior(RecursionLimitBehavior.CONTINUE_WITHOUT_EXPANSION)
            .printToString(nested60);
    assertThat(fallback60).doesNotContain("i: 42");
    assertThat(fallback60)
        .contains("type_url: \"type.googleapis.com/proto2_wireformat_unittest.TestMessageSet\"");

    // Raised limit above 100 propagates through MessageSet extensions inside Any.
    String expanded60 =
        basePrinter
            .usingRecursionLimit(150)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL)
            .printToString(nested60);
    assertThat(expanded60).contains("i: 42");
    assertThat(expanded60).doesNotContain("type_url:");
  }

  @Test
  public void testPrintAnyWithMapEntryOmittingMessageValueRespectsRecursionLimit()
      throws Exception {
    TypeRegistry typeRegistry = TypeRegistry.newBuilder().add(TestMap.getDescriptor()).build();
    TextFormat.Printer basePrinter = TextFormat.printer().usingTypeRegistry(typeRegistry);

    // Wire bytes for TestMap with an int32_to_message_field entry containing only key=1 and
    // omitting the message value (which DynamicMessage synthesizes as a default MessageValue).
    ByteString entryWithoutValue =
        UnknownFieldSet.newBuilder()
            .addField(1, UnknownFieldSet.Field.newBuilder().addVarint(1).build())
            .build()
            .toByteString();
    ByteString testMapWire =
        UnknownFieldSet.newBuilder()
            .addField(
                TestMap.INT32_TO_MESSAGE_FIELD_FIELD_NUMBER,
                UnknownFieldSet.Field.newBuilder().addLengthDelimited(entryWithoutValue).build())
            .build()
            .toByteString();
    Any anyWithOmittedMapValue =
        Any.newBuilder()
            .setTypeUrl("type.googleapis.com/" + TestMap.getDescriptor().getFullName())
            .setValue(testMapWire)
            .build();

    // Total depth = 3: Any (1) -> MapEntry (2) -> synthesized MessageValue (3).
    // At limit 2, both FAIL and CONTINUE_WITHOUT_EXPANSION fall back cleanly without partial
    // output.
    for (RecursionLimitBehavior behavior : RecursionLimitBehavior.values()) {
      String fallback =
          basePrinter
              .usingRecursionLimit(2)
              .usingRecursionLimitBehavior(behavior)
              .printToString(anyWithOmittedMapValue);
      assertThat(fallback).contains("type_url:");
      assertThat(fallback).doesNotContain("[type.googleapis.com/");
      assertThat(fallback).doesNotContain("int32_to_message_field");
    }

    // At limit 3, expands cleanly and round-trips through TextFormat.Parser at limit 3.
    String expanded =
        basePrinter
            .usingRecursionLimit(3)
            .usingRecursionLimitBehavior(RecursionLimitBehavior.FAIL)
            .printToString(anyWithOmittedMapValue);
    assertThat(expanded).contains("[type.googleapis.com/");
    assertThat(expanded).contains("int32_to_message_field");
    assertThat(expanded).doesNotContain("type_url:");
    Any.Builder parsed = Any.newBuilder();
    TextFormat.Parser.newBuilder()
        .setTypeRegistry(typeRegistry)
        .setRecursionLimit(3)
        .build()
        .merge(expanded, parsed);
    assertThat(parsed.build().getTypeUrl()).isEqualTo(anyWithOmittedMapValue.getTypeUrl());
  }

  private static TextFormat.Printer anyTestPrinter() {
    TypeRegistry registry =
        TypeRegistry.newBuilder()
            .add(Any.getDescriptor())
            .add(TestAny.getDescriptor())
            .add(TestAllTypes.getDescriptor())
            .add(TestRecursiveMessage.getDescriptor())
            .build();
    return TextFormat.printer().usingTypeRegistry(registry);
  }

  private static Any makeNestedAny(int depth) {
    Any current = Any.pack(TestAllTypes.newBuilder().setOptionalInt32(42).build());
    for (int i = 1; i < depth; i++) {
      current = Any.pack(current);
    }
    return current;
  }

  private static Any makeAlternatingTestAny(int pairs) {
    Any current = Any.pack(TestAllTypes.newBuilder().setOptionalInt32(42).build());
    for (int i = 0; i < pairs; i++) {
      current = Any.pack(TestAny.newBuilder().setValue(current).build());
    }
    return current;
  }

  private static TestRecursiveMessage makeRecursiveMessageWithLeafUnknowns(
      int depth, UnknownFieldSet unknowns) {
    TestRecursiveMessage current =
        TestRecursiveMessage.newBuilder().setUnknownFields(unknowns).build();
    for (int i = 0; i < depth; i++) {
      current = TestRecursiveMessage.newBuilder().setA(current).build();
    }
    return current;
  }
}
