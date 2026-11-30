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

import com.google.protobuf.DescriptorProtos.DescriptorProto;
import com.google.protobuf.DescriptorProtos.DescriptorProto.ExtensionRange;
import com.google.protobuf.DescriptorProtos.Edition;
import com.google.protobuf.DescriptorProtos.EnumDescriptorProto;
import com.google.protobuf.DescriptorProtos.EnumValueDescriptorProto;
import com.google.protobuf.DescriptorProtos.FeatureSetDefaults;
import com.google.protobuf.DescriptorProtos.FeatureSetDefaults.FeatureSetEditionDefault;
import com.google.protobuf.DescriptorProtos.FieldDescriptorProto;
import com.google.protobuf.DescriptorProtos.FieldOptions;
import com.google.protobuf.DescriptorProtos.FileDescriptorProto;
import com.google.protobuf.DescriptorProtos.FileOptions;
import com.google.protobuf.DescriptorProtos.MessageOptions;
import com.google.protobuf.DescriptorProtos.MethodDescriptorProto;
import com.google.protobuf.DescriptorProtos.OneofDescriptorProto;
import com.google.protobuf.DescriptorProtos.ServiceDescriptorProto;
import com.google.protobuf.Descriptors.Descriptor;
import com.google.protobuf.Descriptors.DescriptorValidationException;
import com.google.protobuf.Descriptors.EnumDescriptor;
import com.google.protobuf.Descriptors.EnumValueDescriptor;
import com.google.protobuf.Descriptors.FieldDescriptor;
import com.google.protobuf.Descriptors.FileDescriptor;
import com.google.protobuf.Descriptors.FileDescriptorTables;
import com.google.protobuf.Descriptors.MethodDescriptor;
import com.google.protobuf.Descriptors.OneofDescriptor;
import com.google.protobuf.Descriptors.ServiceDescriptor;
import com.google.protobuf.test.UnittestImport;
import com.google.protobuf.test.UnittestImport.ImportEnum;
import com.google.protobuf.test.UnittestImport.ImportEnumForMap;
import legacy_features_unittest.UnittestLegacyFeatures;
import pb.EnumFeature;
import pb.UnittestFeatures;
import proto2_unittest.TestCustomOptions;
import proto2_unittest.UnittestCustomOptions;
import proto2_unittest.UnittestProto;
import proto2_unittest.UnittestProto.ForeignEnum;
import proto2_unittest.UnittestProto.ForeignMessage;
import proto2_unittest.UnittestProto.TestAllExtensions;
import proto2_unittest.UnittestProto.TestAllTypes;
import proto2_unittest.UnittestProto.TestExtremeDefaultValues;
import proto2_unittest.UnittestProto.TestJsonName;
import proto2_unittest.UnittestProto.TestMultipleExtensionRanges;
import proto2_unittest.UnittestProto.TestRequired;
import proto2_unittest.UnittestProto.TestReservedEnumFields;
import proto2_unittest.UnittestProto.TestReservedFields;
import proto2_unittest.UnittestRetention;
import protobuf_unittest.UnittestProto3Extensions.Proto3FileExtensions;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.FutureTask;
import org.junit.Before;
import org.junit.Test;
import org.junit.experimental.runners.Enclosed;
import org.junit.runner.RunWith;

import proto2_unittest.NestedExtension;
import proto2_unittest.NonNestedExtension;

/** Unit test for {@link Descriptors}. */
@RunWith(Enclosed.class)
public class DescriptorsTest {

  public static class GeneralDescriptorsTest {
    // Regression test for bug where referencing a FieldDescriptor.Type value
    // before a FieldDescriptorProto.Type value would yield a
    // ExceptionInInitializerError.
    @SuppressWarnings("unused")
    private static final Object STATIC_INIT_TEST = FieldDescriptor.Type.BOOL;

    @Test
    public void testFieldTypeEnumMapping() throws Exception {
      assertThat(FieldDescriptor.Type.values())
          .hasLength(FieldDescriptorProto.Type.values().length);
      for (FieldDescriptor.Type type : FieldDescriptor.Type.values()) {
        FieldDescriptorProto.Type protoType = type.toProto();
        assertThat(protoType.name()).isEqualTo("TYPE_" + type.name());
        assertThat(FieldDescriptor.Type.valueOf(protoType)).isEqualTo(type);
      }
    }

    @Test
    public void testFileDescriptor() throws Exception {
      FileDescriptor file = UnittestProto.getDescriptor();

      assertThat(file.isPlaceholder()).isFalse();
      assertThat(file.getName()).isEqualTo("google/protobuf/unittest.proto");
      assertThat(file.getPackage()).isEqualTo("proto2_unittest");
      assertThat(file.getOptions().getJavaOuterClassname()).isEqualTo("UnittestProto");
      assertThat(file.toProto().getName()).isEqualTo("google/protobuf/unittest.proto");

      assertThat(file.getDependencies()).containsExactly(UnittestImport.getDescriptor());

      Descriptor messageType = TestAllTypes.getDescriptor();
      assertThat(file.getMessageTypes().get(0)).isEqualTo(messageType);
      assertThat(file.findMessageTypeByName("TestAllTypes")).isEqualTo(messageType);
      assertThat(file.findMessageTypeByName("NoSuchType")).isNull();
      assertThat(file.findMessageTypeByName("proto2_unittest.TestAllTypes")).isNull();
      for (int i = 0; i < file.getMessageTypes().size(); i++) {
        assertThat(file.getMessageTypes().get(i).getIndex()).isEqualTo(i);
      }

      EnumDescriptor enumType = ForeignEnum.getDescriptor();
      assertThat(file.getEnumTypes().get(0)).isEqualTo(enumType);
      assertThat(file.findEnumTypeByName("ForeignEnum")).isEqualTo(enumType);
      assertThat(file.findEnumTypeByName("NoSuchType")).isNull();
      assertThat(file.findEnumTypeByName("proto2_unittest.ForeignEnum")).isNull();
      assertThat(UnittestImport.getDescriptor().getEnumTypes())
          .containsExactly(ImportEnum.getDescriptor(), ImportEnumForMap.getDescriptor())
          .inOrder();
      for (int i = 0; i < file.getEnumTypes().size(); i++) {
        assertThat(file.getEnumTypes().get(i).getIndex()).isEqualTo(i);
      }

      FieldDescriptor extension = UnittestProto.optionalInt32Extension.getDescriptor();
      assertThat(file.getExtensions().get(0)).isEqualTo(extension);
      assertThat(file.findExtensionByName("optional_int32_extension")).isEqualTo(extension);
      assertThat(file.findExtensionByName("no_such_ext")).isNull();
      assertThat(file.findExtensionByName("proto2_unittest.optional_int32_extension")).isNull();
      assertThat(UnittestImport.getDescriptor().getExtensions()).isEqualTo(Collections.emptyList());
      for (int i = 0; i < file.getExtensions().size(); i++) {
        assertThat(file.getExtensions().get(i).getIndex()).isEqualTo(i);
      }
    }

    @Test
    public void testFileDescriptorGetEdition() throws Exception {
      FileDescriptorProto proto2 = FileDescriptorProto.newBuilder().setSyntax("proto2").build();
      FileDescriptor file2 = Descriptors.FileDescriptor.buildFrom(proto2, new FileDescriptor[0]);
      assertThat(file2.getEdition()).isEqualTo(Edition.EDITION_PROTO2);

      FileDescriptorProto proto3 = FileDescriptorProto.newBuilder().setSyntax("proto3").build();
      FileDescriptor file3 = Descriptors.FileDescriptor.buildFrom(proto3, new FileDescriptor[0]);
      assertThat(file3.getEdition()).isEqualTo(Edition.EDITION_PROTO3);

      FileDescriptorProto protoEdition =
          FileDescriptorProto.newBuilder()
              .setSyntax("editions")
              .setEdition(Edition.EDITION_2023)
              .build();
      FileDescriptor fileEdition =
          Descriptors.FileDescriptor.buildFrom(protoEdition, new FileDescriptor[0]);
      assertThat(fileEdition.getEdition()).isEqualTo(Edition.EDITION_2023);

      FileDescriptorProto protoMissingEdition =
          FileDescriptorProto.newBuilder().setSyntax("editions").build();
      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () ->
                  Descriptors.FileDescriptor.buildFrom(protoMissingEdition, new FileDescriptor[0]));
      assertThat(exception)
          .hasMessageThat()
          .contains("Edition EDITION_UNKNOWN is lower than the minimum supported edition");

      FileDescriptorProto protoTooHighEdition =
          FileDescriptorProto.newBuilder()
              .setSyntax("editions")
              .setEdition(Edition.EDITION_99999_TEST_ONLY)
              .build();
      DescriptorValidationException highException =
          assertThrows(
              DescriptorValidationException.class,
              () ->
                  Descriptors.FileDescriptor.buildFrom(protoTooHighEdition, new FileDescriptor[0]));
      assertThat(highException)
          .hasMessageThat()
          .contains(
              "Edition EDITION_99999_TEST_ONLY is greater than the maximum supported edition");
    }

    @Test
    public void testFileDescriptorCopyHeadingTo() throws Exception {
      FileDescriptorProto.Builder protoBuilder =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .setPackage("foo.bar.baz")
              .setSyntax("proto2")
              .setOptions(FileOptions.newBuilder().setJavaPackage("foo.bar.baz").build())
              // Won't be copied.
              .addMessageType(DescriptorProto.newBuilder().setName("Foo").build());
      FileDescriptor file2 =
          Descriptors.FileDescriptor.buildFrom(protoBuilder.build(), new FileDescriptor[0]);
      FileDescriptorProto.Builder protoBuilder2 = FileDescriptorProto.newBuilder();
      file2.copyHeadingTo(protoBuilder2);
      FileDescriptorProto toProto2 = protoBuilder2.build();
      assertThat(toProto2.getName()).isEqualTo("foo.proto");
      assertThat(toProto2.getPackage()).isEqualTo("foo.bar.baz");
      assertThat(toProto2.getSyntax()).isEqualTo("proto2");
      assertThat(toProto2.getOptions().getJavaPackage()).isEqualTo("foo.bar.baz");
      assertThat(toProto2.getMessageTypeList()).isEmpty();

      protoBuilder.setSyntax("proto3");
      FileDescriptor file3 =
          Descriptors.FileDescriptor.buildFrom(protoBuilder.build(), new FileDescriptor[0]);
      FileDescriptorProto.Builder protoBuilder3 = FileDescriptorProto.newBuilder();
      file3.copyHeadingTo(protoBuilder3);
      FileDescriptorProto toProto3 = protoBuilder3.build();
      assertThat(toProto3.getName()).isEqualTo("foo.proto");
      assertThat(toProto3.getPackage()).isEqualTo("foo.bar.baz");
      assertThat(toProto3.getSyntax()).isEqualTo("proto3");
      assertThat(toProto2.getOptions().getJavaPackage()).isEqualTo("foo.bar.baz");
      assertThat(toProto3.getMessageTypeList()).isEmpty();
    }

    @Test
    public void testDescriptor() throws Exception {
      Descriptor messageType = TestAllTypes.getDescriptor();
      assertThat(messageType.isPlaceholder()).isFalse();

      Descriptor nestedType = TestAllTypes.NestedMessage.getDescriptor();
      assertThat(nestedType.isPlaceholder()).isFalse();

      assertThat(messageType.getName()).isEqualTo("TestAllTypes");
      assertThat(messageType.getFullName()).isEqualTo("proto2_unittest.TestAllTypes");
      assertThat(messageType.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(messageType.getContainingType()).isNull();
      assertThat(messageType.getOptions())
          .isEqualTo(DescriptorProtos.MessageOptions.getDefaultInstance());
      assertThat(messageType.toProto().getName()).isEqualTo("TestAllTypes");

      assertThat(nestedType.getName()).isEqualTo("NestedMessage");
      assertThat(nestedType.getFullName()).isEqualTo("proto2_unittest.TestAllTypes.NestedMessage");
      assertThat(nestedType.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(nestedType.getContainingType()).isEqualTo(messageType);

      FieldDescriptor field = messageType.getFields().get(0);
      assertThat(field.getName()).isEqualTo("optional_int32");
      assertThat(messageType.findFieldByName("optional_int32")).isEqualTo(field);
      assertThat(messageType.findFieldByName("no_such_field")).isNull();
      assertThat(messageType.findFieldByNumber(1)).isEqualTo(field);
      assertThat(messageType.findFieldByNumber(571283)).isNull();
      for (int i = 0; i < messageType.getFields().size(); i++) {
        assertThat(messageType.getFields().get(i).getIndex()).isEqualTo(i);
      }

      assertThat(messageType.getNestedTypes().get(0)).isEqualTo(nestedType);
      assertThat(messageType.findNestedTypeByName("NestedMessage")).isEqualTo(nestedType);
      assertThat(messageType.findNestedTypeByName("NoSuchType")).isNull();
      for (int i = 0; i < messageType.getNestedTypes().size(); i++) {
        assertThat(messageType.getNestedTypes().get(i).getIndex()).isEqualTo(i);
      }

      EnumDescriptor enumType = TestAllTypes.NestedEnum.getDescriptor();
      assertThat(messageType.getEnumTypes().get(0)).isEqualTo(enumType);
      assertThat(messageType.findEnumTypeByName("NestedEnum")).isEqualTo(enumType);
      assertThat(messageType.findEnumTypeByName("NoSuchType")).isNull();
      for (int i = 0; i < messageType.getEnumTypes().size(); i++) {
        assertThat(messageType.getEnumTypes().get(i).getIndex()).isEqualTo(i);
      }
    }

    @Test
    public void testFieldDescriptor() throws Exception {
      Descriptor messageType = TestAllTypes.getDescriptor();
      FieldDescriptor primitiveField = messageType.findFieldByName("optional_int32");
      FieldDescriptor enumField = messageType.findFieldByName("optional_nested_enum");
      FieldDescriptor messageField = messageType.findFieldByName("optional_foreign_message");
      FieldDescriptor cordField = messageType.findFieldByName("optional_cord");
      FieldDescriptor extension = UnittestProto.optionalInt32Extension.getDescriptor();
      FieldDescriptor nestedExtension = TestRequired.single.getDescriptor();

      assertThat(primitiveField.getName()).isEqualTo("optional_int32");
      assertThat(primitiveField.getFullName())
          .isEqualTo("proto2_unittest.TestAllTypes.optional_int32");
      assertThat(primitiveField.getNumber()).isEqualTo(1);
      assertThat(primitiveField.getContainingType()).isEqualTo(messageType);
      assertThat(primitiveField.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(primitiveField.getType()).isEqualTo(FieldDescriptor.Type.INT32);
      assertThat(primitiveField.getJavaType()).isEqualTo(FieldDescriptor.JavaType.INT);
      assertThat(primitiveField.getOptions())
          .isEqualTo(DescriptorProtos.FieldOptions.getDefaultInstance());
      assertThat(primitiveField.isExtension()).isFalse();
      assertThat(primitiveField.toProto().getName()).isEqualTo("optional_int32");

      assertThat(enumField.getName()).isEqualTo("optional_nested_enum");
      assertThat(enumField.getType()).isEqualTo(FieldDescriptor.Type.ENUM);
      assertThat(enumField.getJavaType()).isEqualTo(FieldDescriptor.JavaType.ENUM);
      assertThat(enumField.getEnumType()).isEqualTo(TestAllTypes.NestedEnum.getDescriptor());

      assertThat(messageField.getName()).isEqualTo("optional_foreign_message");
      assertThat(messageField.getType()).isEqualTo(FieldDescriptor.Type.MESSAGE);
      assertThat(messageField.getJavaType()).isEqualTo(FieldDescriptor.JavaType.MESSAGE);
      assertThat(messageField.getMessageType()).isEqualTo(ForeignMessage.getDescriptor());

      assertThat(cordField.getName()).isEqualTo("optional_cord");
      assertThat(cordField.getType()).isEqualTo(FieldDescriptor.Type.STRING);
      assertThat(cordField.getJavaType()).isEqualTo(FieldDescriptor.JavaType.STRING);
      assertThat(cordField.getOptions().getCtype())
          .isEqualTo(DescriptorProtos.FieldOptions.CType.CORD);

      assertThat(extension.getName()).isEqualTo("optional_int32_extension");
      assertThat(extension.getFullName()).isEqualTo("proto2_unittest.optional_int32_extension");
      assertThat(extension.getNumber()).isEqualTo(1);
      assertThat(extension.getContainingType()).isEqualTo(TestAllExtensions.getDescriptor());
      assertThat(extension.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(extension.getType()).isEqualTo(FieldDescriptor.Type.INT32);
      assertThat(extension.getJavaType()).isEqualTo(FieldDescriptor.JavaType.INT);
      assertThat(extension.getOptions())
          .isEqualTo(DescriptorProtos.FieldOptions.getDefaultInstance());
      assertThat(extension.isExtension()).isTrue();
      assertThat(extension.getExtensionScope()).isNull();
      assertThat(extension.toProto().getName()).isEqualTo("optional_int32_extension");

      assertThat(nestedExtension.getName()).isEqualTo("single");
      assertThat(nestedExtension.getFullName()).isEqualTo("proto2_unittest.TestRequired.single");
      assertThat(nestedExtension.getExtensionScope()).isEqualTo(TestRequired.getDescriptor());
    }

    @Test
    public void testFieldDescriptorLabel() throws Exception {
      FieldDescriptor requiredField = TestRequired.getDescriptor().findFieldByName("a");
      FieldDescriptor optionalField =
          TestAllTypes.getDescriptor().findFieldByName("optional_int32");
      FieldDescriptor repeatedField =
          TestAllTypes.getDescriptor().findFieldByName("repeated_int32");

      assertThat(requiredField.isRequired()).isTrue();
      assertThat(requiredField.isRepeated()).isFalse();
      assertThat(optionalField.isRequired()).isFalse();
      assertThat(optionalField.isRepeated()).isFalse();
      assertThat(repeatedField.isRequired()).isFalse();
      assertThat(repeatedField.isRepeated()).isTrue();
    }

    @Test
    public void testFieldDescriptorJsonName() throws Exception {
      FieldDescriptor requiredField = TestRequired.getDescriptor().findFieldByName("a");
      FieldDescriptor optionalField =
          TestAllTypes.getDescriptor().findFieldByName("optional_int32");
      FieldDescriptor repeatedField =
          TestAllTypes.getDescriptor().findFieldByName("repeated_int32");
      assertThat(requiredField.getJsonName()).isEqualTo("a");
      assertThat(optionalField.getJsonName()).isEqualTo("optionalInt32");
      assertThat(repeatedField.getJsonName()).isEqualTo("repeatedInt32");
    }

    @Test
    public void testFieldDescriptorDefault() throws Exception {
      Descriptor d = TestAllTypes.getDescriptor();
      assertThat(d.findFieldByName("optional_int32").hasDefaultValue()).isFalse();
      assertThat(d.findFieldByName("optional_int32").getDefaultValue()).isEqualTo(0);
      assertThat(d.findFieldByName("default_int32").hasDefaultValue()).isTrue();
      assertThat(d.findFieldByName("default_int32").getDefaultValue()).isEqualTo(41);

      d = TestExtremeDefaultValues.getDescriptor();
      assertThat(d.findFieldByName("escaped_bytes").getDefaultValue())
          .isEqualTo(
              ByteString.copyFrom(
                  "\0\001\007\b\f\n\r\t\013\\\'\"\u00fe".getBytes(StandardCharsets.ISO_8859_1)));
      assertThat(d.findFieldByName("large_uint32").getDefaultValue()).isEqualTo(-1);
      assertThat(d.findFieldByName("large_uint64").getDefaultValue()).isEqualTo(-1L);
    }

    @Test
    public void testFieldDescriptorLegacyEnumFieldTreatedAsOpen() throws Exception {
      // Make an open enum definition and message that treats enum fields as open.

      FileDescriptorProto openEnumFile =
          FileDescriptorProto.newBuilder()
              .setName("open_enum.proto")
              .setSyntax("proto3")
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("TestEnumOpen")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder()
                              .setName("TestEnumOpen_VALUE0")
                              .setNumber(0)
                              .build())
                      .build())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("TestOpenEnumField")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("int_field")
                              .setNumber(1)
                              .setType(FieldDescriptorProto.Type.TYPE_INT32)
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("open_enum")
                              .setNumber(2)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("TestEnumOpen")
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .build())
              .build();
      FileDescriptor openEnumFileDescriptor =
          Descriptors.FileDescriptor.buildFrom(openEnumFile, new FileDescriptor[0]);
      Descriptor openMessage = openEnumFileDescriptor.getMessageTypes().get(0);
      EnumDescriptor openEnum = openEnumFileDescriptor.findEnumTypeByName("TestEnumOpen");
      assertThat(openEnum.isClosed()).isFalse();
      assertThat(openMessage.findFieldByName("int_field").legacyEnumFieldTreatedAsClosed())
          .isFalse();
      assertThat(openMessage.findFieldByName("open_enum").legacyEnumFieldTreatedAsClosed())
          .isFalse();
    }

    @Test
    public void testEditionFieldDescriptorLegacyEnumFieldTreatedAsClosedUnknown() throws Exception {
      // Make an open enum definition.
      FileDescriptorProto openEnumFile =
          FileDescriptorProto.newBuilder()
              .setName("open_enum.proto")
              .setSyntax("editions")
              .setEdition(Edition.EDITION_2023)
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("TestEnumOpen")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder()
                              .setName("TestEnumOpen_VALUE0")
                              .setNumber(0)
                              .build())
                      .build())
              .build();
      FileDescriptor openFileDescriptor =
          Descriptors.FileDescriptor.buildFrom(openEnumFile, new FileDescriptor[0]);
      EnumDescriptor openEnum = openFileDescriptor.getEnumTypes().get(0);
      assertThat(openEnum.isClosed()).isFalse();

      // Create a message that treats enum fields as closed.
      FileDescriptorProto editionsClosedEnumFile =
          FileDescriptorProto.newBuilder()
              .setName("editions_closed_enum_field.proto")
              .addDependency("open_enum.proto")
              .setSyntax("editions")
              .setEdition(Edition.EDITION_2023)
              .setOptions(
                  FileOptions.newBuilder()
                      .setFeatures(
                          DescriptorProtos.FeatureSet.newBuilder()
                              .setEnumType(DescriptorProtos.FeatureSet.EnumType.CLOSED)
                              .build())
                      .build())
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("TestEnum")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder()
                              .setName("TestEnum_VALUE0")
                              .setNumber(0)
                              .build())
                      .build())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("TestClosedEnumField")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("int_field")
                              .setNumber(1)
                              .setType(FieldDescriptorProto.Type.TYPE_INT32)
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("open_enum")
                              .setNumber(2)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("TestEnumOpen")
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setOptions(
                                  DescriptorProtos.FieldOptions.newBuilder()
                                      .setFeatures(
                                          DescriptorProtos.FeatureSet.newBuilder()
                                              .setExtension(
                                                  JavaFeaturesProto.java_,
                                                  JavaFeaturesProto.JavaFeatures.newBuilder()
                                                      .setLegacyClosedEnum(true)
                                                      .build())
                                              .build())
                                      .build())
                              .build())
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("closed_enum")
                              .setNumber(3)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("TestEnum")
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .build())
              .build();
      // Ensure Java features are in unknown fields.
      editionsClosedEnumFile =
          FileDescriptorProto.parseFrom(
              editionsClosedEnumFile.toByteString(), ExtensionRegistry.getEmptyRegistry());
      Descriptor editionsClosedMessage =
          Descriptors.FileDescriptor.buildFrom(
                  editionsClosedEnumFile, new FileDescriptor[] {openFileDescriptor})
              .getMessageTypes()
              .get(0);
      assertThat(
              editionsClosedMessage.findFieldByName("int_field").legacyEnumFieldTreatedAsClosed())
          .isFalse();
      assertThat(
              editionsClosedMessage.findFieldByName("closed_enum").legacyEnumFieldTreatedAsClosed())
          .isTrue();
      assertThat(
              editionsClosedMessage.findFieldByName("open_enum").legacyEnumFieldTreatedAsClosed())
          .isTrue();
    }

    @Test
    public void testEditionFieldDescriptorLegacyEnumFieldTreatedAsClosedCustomPool()
        throws Exception {

      FileDescriptor javaFeaturesDescriptor =
          Descriptors.FileDescriptor.buildFrom(
              JavaFeaturesProto.getDescriptor().toProto(),
              new FileDescriptor[] {DescriptorProtos.getDescriptor()});
      // Make an open enum definition.
      FileDescriptorProto openEnumFile =
          FileDescriptorProto.newBuilder()
              .setName("open_enum.proto")
              .setSyntax("editions")
              .setEdition(Edition.EDITION_2023)
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("TestEnumOpen")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder()
                              .setName("TestEnumOpen_VALUE0")
                              .setNumber(0)
                              .build())
                      .build())
              .build();
      FileDescriptor openFileDescriptor =
          Descriptors.FileDescriptor.buildFrom(openEnumFile, new FileDescriptor[0]);
      EnumDescriptor openEnum = openFileDescriptor.getEnumTypes().get(0);
      assertThat(openEnum.isClosed()).isFalse();

      // Create a message that treats enum fields as closed.
      FileDescriptorProto editionsClosedEnumFile =
          FileDescriptorProto.newBuilder()
              .setName("editions_closed_enum_field.proto")
              .addDependency("open_enum.proto")
              .setSyntax("editions")
              .setEdition(Edition.EDITION_2023)
              .setOptions(
                  FileOptions.newBuilder()
                      .setFeatures(
                          DescriptorProtos.FeatureSet.newBuilder()
                              .setEnumType(DescriptorProtos.FeatureSet.EnumType.CLOSED)
                              .build())
                      .build())
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("TestEnum")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder()
                              .setName("TestEnum_VALUE0")
                              .setNumber(0)
                              .build())
                      .build())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("TestClosedEnumField")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("int_field")
                              .setNumber(1)
                              .setType(FieldDescriptorProto.Type.TYPE_INT32)
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("open_enum")
                              .setNumber(2)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("TestEnumOpen")
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setOptions(
                                  DescriptorProtos.FieldOptions.newBuilder()
                                      .setFeatures(
                                          DescriptorProtos.FeatureSet.newBuilder()
                                              .setField(
                                                  // Set extension using custom descriptor
                                                  javaFeaturesDescriptor.findExtensionByName(
                                                      JavaFeaturesProto.java_
                                                          .getDescriptor()
                                                          .getName()),
                                                  JavaFeaturesProto.JavaFeatures.newBuilder()
                                                      .setLegacyClosedEnum(true)
                                                      .build())
                                              .build())
                                      .build())
                              .build())
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("closed_enum")
                              .setNumber(3)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("TestEnum")
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .build())
                      .build())
              .build();
      Descriptor editionsClosedMessage =
          Descriptors.FileDescriptor.buildFrom(
                  editionsClosedEnumFile,
                  new FileDescriptor[] {openFileDescriptor, javaFeaturesDescriptor})
              .getMessageTypes()
              .get(0);
      assertThat(
              editionsClosedMessage.findFieldByName("int_field").legacyEnumFieldTreatedAsClosed())
          .isFalse();
      assertThat(
              editionsClosedMessage.findFieldByName("closed_enum").legacyEnumFieldTreatedAsClosed())
          .isTrue();
      assertThat(
              editionsClosedMessage.findFieldByName("open_enum").legacyEnumFieldTreatedAsClosed())
          .isTrue();
    }

    @Test
    public void testEnumDescriptor() throws Exception {
      EnumDescriptor enumType = ForeignEnum.getDescriptor();
      EnumDescriptor nestedType = TestAllTypes.NestedEnum.getDescriptor();

      assertThat(enumType.getName()).isEqualTo("ForeignEnum");
      assertThat(enumType.getFullName()).isEqualTo("proto2_unittest.ForeignEnum");
      assertThat(enumType.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(enumType.isClosed()).isTrue();
      assertThat(enumType.getContainingType()).isNull();
      assertThat(enumType.getOptions())
          .isEqualTo(DescriptorProtos.EnumOptions.getDefaultInstance());

      assertThat(nestedType.getName()).isEqualTo("NestedEnum");
      assertThat(nestedType.getFullName()).isEqualTo("proto2_unittest.TestAllTypes.NestedEnum");
      assertThat(nestedType.getFile()).isEqualTo(UnittestProto.getDescriptor());
      assertThat(nestedType.getContainingType()).isEqualTo(TestAllTypes.getDescriptor());

      EnumValueDescriptor value = ForeignEnum.FOREIGN_FOO.getValueDescriptor();
      assertThat(enumType.getValues().get(0)).isEqualTo(value);
      assertThat(value.getName()).isEqualTo("FOREIGN_FOO");
      assertThat(value.toString()).isEqualTo("FOREIGN_FOO");
      assertThat(value.getNumber()).isEqualTo(4);
      assertThat(enumType.findValueByName("FOREIGN_FOO")).isEqualTo(value);
      assertThat(enumType.findValueByNumber(4)).isEqualTo(value);
      assertThat(enumType.findValueByName("NO_SUCH_VALUE")).isNull();
      for (int i = 0; i < enumType.getValues().size(); i++) {
        assertThat(enumType.getValues().get(i).getIndex()).isEqualTo(i);
      }
    }

    @Test
    public void testCustomOptions() throws Exception {
      // Get the descriptor indirectly from a dependent proto class. This is to
      // ensure that when a proto class is loaded, custom options defined in its
      // dependencies are also properly initialized.
      Descriptor descriptor =
          TestCustomOptions.TestMessageWithCustomOptionsContainer.getDescriptor()
              .findFieldByName("field")
              .getMessageType();

      assertThat(descriptor.getOptions().hasExtension(UnittestCustomOptions.messageOpt1)).isTrue();
      assertThat(descriptor.getOptions().getExtension(UnittestCustomOptions.messageOpt1))
          .isEqualTo(Integer.valueOf(-56));

      FieldDescriptor field = descriptor.findFieldByName("field1");
      assertThat(field).isNotNull();

      assertThat(field.getOptions().hasExtension(UnittestCustomOptions.fieldOpt1)).isTrue();
      assertThat(field.getOptions().getExtension(UnittestCustomOptions.fieldOpt1))
          .isEqualTo(Long.valueOf(8765432109L));

      OneofDescriptor oneof = descriptor.getOneofs().get(0);
      assertThat(oneof).isNotNull();

      assertThat(oneof.getOptions().hasExtension(UnittestCustomOptions.oneofOpt1)).isTrue();
      assertThat(oneof.getOptions().getExtension(UnittestCustomOptions.oneofOpt1))
          .isEqualTo(Integer.valueOf(-99));

      EnumDescriptor enumType =
          UnittestCustomOptions.TestMessageWithCustomOptions.AnEnum.getDescriptor();

      assertThat(enumType.getOptions().hasExtension(UnittestCustomOptions.enumOpt1)).isTrue();
      assertThat(enumType.getOptions().getExtension(UnittestCustomOptions.enumOpt1))
          .isEqualTo(Integer.valueOf(-789));
    }

    @Test
    public void testOptionRetention() throws Exception {
      // Verify that options with RETENTION_SOURCE are stripped from the
      // generated descriptors.
      FileOptions options = UnittestRetention.getDescriptor().getOptions();
      assertThat(options.hasExtension(UnittestRetention.plainOption)).isTrue();
      assertThat(options.hasExtension(UnittestRetention.runtimeRetentionOption)).isTrue();
      assertThat(options.hasExtension(UnittestRetention.sourceRetentionOption)).isFalse();
    }

    /** Test that the FieldDescriptor.Type enum is the same as the WireFormat.FieldType enum. */
    @Test
    public void testFieldTypeTablesMatch() throws Exception {
      FieldDescriptor.Type[] values1 = FieldDescriptor.Type.values();
      WireFormat.FieldType[] values2 = WireFormat.FieldType.values();

      assertThat(values1).hasLength(values2.length);

      for (int i = 0; i < values1.length; i++) {
        assertThat(values1[i].toString()).isEqualTo(values2[i].toString());
      }
    }

    /** Test that the FieldDescriptor.JavaType enum is the same as the WireFormat.JavaType enum. */
    @Test
    public void testJavaTypeTablesMatch() throws Exception {
      FieldDescriptor.JavaType[] values1 = FieldDescriptor.JavaType.values();
      WireFormat.JavaType[] values2 = WireFormat.JavaType.values();

      assertThat(values1).hasLength(values2.length);

      for (int i = 0; i < values1.length; i++) {
        assertThat(values1[i].toString()).isEqualTo(values2[i].toString());
      }
    }

    @Test
    public void testEnormousDescriptor() throws Exception {
      // The descriptor for this file is larger than 64k, yet it did not cause
      // a compiler error due to an over-long string literal.
      assertThat(UnittestEnormousDescriptor.getDescriptor().toProto().getSerializedSize())
          .isGreaterThan(65536);
    }

    /** Tests that the DescriptorValidationException works as intended. */
    @Test
    public void testDescriptorValidatorException() throws Exception {
      FileDescriptorProto fileDescriptorProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setType(FieldDescriptorProto.Type.TYPE_INT32)
                              .setName("foo")
                              .setNumber(1)
                              .setDefaultValue("invalid")
                              .build())
                      .build())
              .build();
      try {
        Descriptors.FileDescriptor.buildFrom(fileDescriptorProto, new FileDescriptor[0]);
        assertWithMessage("DescriptorValidationException expected").fail();
      } catch (DescriptorValidationException e) {
        // Expected; check that the error message contains some useful hints
        assertThat(e).hasMessageThat().contains("foo");
        assertThat(e).hasMessageThat().contains("Foo");
        assertThat(e).hasMessageThat().contains("invalid");
        assertThat(e).hasCauseThat().isInstanceOf(NumberFormatException.class);
        assertThat(e).hasCauseThat().hasMessageThat().contains("invalid");
      }
    }

    @Test
    public void testFieldMissingTypeAndTypeName() {
      FileDescriptorProto fileProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setName("bar")
                              .setNumber(1)))
              .build();

      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () -> Descriptors.FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]));
      assertThat(exception).hasMessageThat().contains("Foo.bar");
      assertThat(exception).hasMessageThat().contains("Field missing type and type_name.");
    }

    /**
     * Tests the translate/crosslink for an example where a message field's name and type name are
     * the same.
     */
    @Test
    public void testDescriptorComplexCrosslink() throws Exception {
      FileDescriptorProto fileDescriptorProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setType(FieldDescriptorProto.Type.TYPE_INT32)
                              .setName("foo")
                              .setNumber(1)
                              .build())
                      .build())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Bar")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Foo")
                              .setName("Foo")
                              .setNumber(1)
                              .build())
                      .build())
              .build();
      // translate and crosslink
      FileDescriptor file =
          Descriptors.FileDescriptor.buildFrom(fileDescriptorProto, new FileDescriptor[0]);
      // verify resulting descriptors
      assertThat(file).isNotNull();
      List<Descriptor> msglist = file.getMessageTypes();
      assertThat(msglist).isNotNull();
      assertThat(msglist).hasSize(2);
      boolean barFound = false;
      for (Descriptor desc : msglist) {
        if (desc.getName().equals("Bar")) {
          barFound = true;
          assertThat(desc.getFields()).isNotNull();
          List<FieldDescriptor> fieldlist = desc.getFields();
          assertThat(fieldlist).isNotNull();
          assertThat(fieldlist).hasSize(1);
          assertThat(fieldlist.get(0).getType()).isSameInstanceAs(FieldDescriptor.Type.MESSAGE);
          assertThat(fieldlist.get(0).getMessageType().getName().equals("Foo")).isTrue();
        }
      }
      assertThat(barFound).isTrue();
    }

    @Test
    public void testDependencyOrder() throws Exception {
      FileDescriptorProto fooProto = FileDescriptorProto.newBuilder().setName("foo.proto").build();
      FileDescriptorProto barProto =
          FileDescriptorProto.newBuilder().setName("bar.proto").addDependency("foo.proto").build();
      FileDescriptorProto bazProto =
          FileDescriptorProto.newBuilder()
              .setName("baz.proto")
              .addDependency("foo.proto")
              .addDependency("bar.proto")
              .addPublicDependency(0)
              .addPublicDependency(1)
              .build();
      FileDescriptor fooFile =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0]);
      FileDescriptor barFile =
          Descriptors.FileDescriptor.buildFrom(barProto, new FileDescriptor[] {fooFile});

      // Items in the FileDescriptor array can be in any order.
      FileDescriptor unused1 =
          Descriptors.FileDescriptor.buildFrom(bazProto, new FileDescriptor[] {fooFile, barFile});
      FileDescriptor unused2 =
          Descriptors.FileDescriptor.buildFrom(bazProto, new FileDescriptor[] {barFile, fooFile});
    }

    @Test
    public void testInvalidPublicDependency() throws Exception {
      FileDescriptorProto fooProto = FileDescriptorProto.newBuilder().setName("foo.proto").build();
      FileDescriptorProto barProto =
          FileDescriptorProto.newBuilder()
              .setName("boo.proto")
              .addDependency("foo.proto")
              .addPublicDependency(1) // Error, should be 0.
              .build();
      FileDescriptor fooFile =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0]);
      try {
        Descriptors.FileDescriptor.buildFrom(barProto, new FileDescriptor[] {fooFile});
        assertWithMessage("DescriptorValidationException expected").fail();
      } catch (DescriptorValidationException e) {
        assertThat(e).hasMessageThat().contains("Invalid public dependency index.");
      }
    }

    @Test
    public void testUnknownFieldsDenied() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1)))
              .build();

      try {
        Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0]);
        assertWithMessage("DescriptorValidationException expected").fail();
      } catch (DescriptorValidationException e) {
        assertThat(e).hasMessageThat().contains("Bar");
        assertThat(e).hasMessageThat().contains("is not defined");
      }
    }

    @Test
    public void testUnknownFieldsAllowed() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("bar.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1)))
              .build();
      FileDescriptor foo =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      assertThat(
              foo.findMessageTypeByName("Foo")
                  .findFieldByName("bar")
                  .getMessageType()
                  .isPlaceholder())
          .isTrue();
      assertThat(
              foo.findMessageTypeByName("Foo")
                  .findFieldByName("bar")
                  .getMessageType()
                  .getFile()
                  .isPlaceholder())
          .isTrue();
    }

    @Test
    public void testUnknownMessageSetExtension() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("message_set.proto")
              .addExtension(
                  FieldDescriptorProto.newBuilder()
                      .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)
                      .setExtendee("MessageSet")
                      .setName("bar")
                      .setNumber(2147476052))
              .build();

      FileDescriptor foo =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      FieldDescriptor field = foo.findExtensionByName("bar");

      assertThat(field.isExtension()).isTrue();
      assertThat(field.getNumber()).isEqualTo(2147476052);
      assertThat(field.getContainingType().isPlaceholder()).isTrue();
      assertThat(field.getContainingType().getFullName()).isEqualTo("MessageSet");
    }

    @Test
    public void testUnknownEnumFieldsAllowed() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("bar.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      // TYPE_ENUM signals that this is an enum field, not a message.
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM))
                      // Default values signal that this must be an enum field, not
                      // a message.
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Baz")
                              .setName("baz")
                              .setNumber(2)
                              .setDefaultValue("BAZ_VALUE")))
              .build();

      FileDescriptor foo =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      FieldDescriptor barField = foo.findMessageTypeByName("Foo").findFieldByName("bar");
      FieldDescriptor bazField = foo.findMessageTypeByName("Foo").findFieldByName("baz");

      assertThat(barField.getEnumType().isPlaceholder()).isTrue();
      assertThat(bazField.getEnumType().isPlaceholder()).isTrue();
      assertThat(barField.hasDefaultValue()).isFalse();
      assertThat(bazField.hasDefaultValue()).isTrue();
      assertThat(bazField.getDefaultValue()).isEqualTo(null);
    }

    @Test
    public void testUnknownEnumFieldsConflictAllowed() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("bar.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      // Trick the parser into thinking these are a message field by not setting
                      // the type or default value.
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1))
                      // TYPE_ENUM signals that this is an enum field, not a message.
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("baz")
                              .setNumber(2)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM))
                      // Default values signal that this must be an enum field, not
                      // a message.
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Baz")
                              .setName("bam")
                              .setNumber(3)
                              .setDefaultValue("BAZ_VALUE")))
              .build();

      FileDescriptor foo =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      FieldDescriptor bazField = foo.findMessageTypeByName("Foo").findFieldByName("baz");
      FieldDescriptor bamField = foo.findMessageTypeByName("Foo").findFieldByName("bam");

      assertThat(bazField.getEnumType().isPlaceholder()).isTrue();
      assertThat(bamField.getEnumType().isPlaceholder()).isTrue();
      assertThat(bazField.hasDefaultValue()).isFalse();
      assertThat(bamField.hasDefaultValue()).isTrue();
      assertThat(bamField.getDefaultValue()).isEqualTo(null);
    }

    @Test
    public void testUnknownFieldWithUnknownNestedType() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .setPackage("com.google.protobuf")
              .addDependency("bar.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("FirstMessage")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("com.google.protobuf.Bar.Baz")
                              .setName("baz")
                              .setNumber(1)))
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(2)))
              .build();

      FileDescriptor foo =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      FieldDescriptor baz = foo.findMessageTypeByName("FirstMessage").findFieldByName("baz");
      FieldDescriptor bar = foo.findMessageTypeByName("Foo").findFieldByName("bar");

      assertThat(baz.getMessageType().isPlaceholder()).isTrue();
      assertThat(bar.getMessageType().isPlaceholder()).isTrue();
    }

    @Test
    public void testPlaceholderDoesNotShadowRealDependency() throws Exception {
      FileDescriptor barFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("bar.proto")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Bar")
                          .addNestedType(DescriptorProto.newBuilder().setName("Qux")))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .setPackage("pkg")
              .addDependency("bar.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName(".pkg.Bar.Baz")
                              .setName("baz")
                              .setNumber(1))
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar.Qux")
                              .setName("qux")
                              .setNumber(2)))
              .build();

      FileDescriptor foo = FileDescriptor.buildFrom(fooProto, new FileDescriptor[] {barFile}, true);
      Descriptor fooMsg = foo.findMessageTypeByName("Foo");
      assertThat(fooMsg.findFieldByName("baz").getMessageType().isPlaceholder()).isTrue();
      assertThat(fooMsg.findFieldByName("qux").getMessageType())
          .isSameInstanceAs(barFile.findMessageTypeByName("Bar").findNestedTypeByName("Qux"));
    }

    @Test
    public void testManyUnknownDependencies() throws Exception {
      DescriptorProto.Builder msg = DescriptorProto.newBuilder().setName("Foo");
      for (int i = 1; i <= 5000; i++) {
        FieldDescriptorProto.Builder field =
            FieldDescriptorProto.newBuilder()
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setTypeName(i % 2 == 0 ? "Missing" : "Missing" + i)
                .setName("f" + i)
                .setNumber(i);
        if (i % 3 == 0) {
          field.setType(FieldDescriptorProto.Type.TYPE_ENUM);
        }
        msg.addField(field);
      }
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .setPackage(dottedPackage(64))
              .addMessageType(msg)
              .build();

      FileDescriptor foo = FileDescriptor.buildFrom(fooProto, new FileDescriptor[0], true);
      Descriptor fooMsg = foo.findMessageTypeByName("Foo");
      assertThat(fooMsg.getFields()).hasSize(5000);
      Descriptor msgPlaceholder = fooMsg.findFieldByName("f1").getMessageType();
      assertThat(msgPlaceholder.isPlaceholder()).isTrue();
      assertThat(msgPlaceholder.getFile().findMessageTypeByName("Missing1")).isNull();
      assertThat(fooMsg.findFieldByName("f3").getEnumType().isPlaceholder()).isTrue();
    }

    @Test
    public void testHiddenDependency() throws Exception {
      FileDescriptorProto barProto =
          FileDescriptorProto.newBuilder()
              .setName("bar.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("Bar"))
              .build();
      FileDescriptorProto forwardProto =
          FileDescriptorProto.newBuilder()
              .setName("forward.proto")
              .addDependency("bar.proto")
              .build();
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("forward.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1)))
              .build();
      FileDescriptor barFile =
          Descriptors.FileDescriptor.buildFrom(barProto, new FileDescriptor[0]);
      FileDescriptor forwardFile =
          Descriptors.FileDescriptor.buildFrom(forwardProto, new FileDescriptor[] {barFile});

      try {
        FileDescriptor unused =
            Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[] {forwardFile});
        assertWithMessage("DescriptorValidationException expected").fail();
      } catch (DescriptorValidationException e) {
        assertThat(e).hasMessageThat().contains("Bar");
        assertThat(e).hasMessageThat().contains("is not defined");
      }
    }

    @Test
    public void testPublicDependency() throws Exception {
      FileDescriptorProto barProto =
          FileDescriptorProto.newBuilder()
              .setName("bar.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("Bar"))
              .build();
      FileDescriptorProto forwardProto =
          FileDescriptorProto.newBuilder()
              .setName("forward.proto")
              .addDependency("bar.proto")
              .addPublicDependency(0)
              .build();
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("forward.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Foo")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setTypeName("Bar")
                              .setName("bar")
                              .setNumber(1)))
              .build();
      FileDescriptor barFile =
          Descriptors.FileDescriptor.buildFrom(barProto, new FileDescriptor[0]);
      FileDescriptor forwardFile =
          Descriptors.FileDescriptor.buildFrom(forwardProto, new FileDescriptor[] {barFile});
      FileDescriptor unused =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[] {forwardFile});
    }

    /** Tests the translate/crosslink for an example with a more complex namespace referencing. */
    @Test
    public void testComplexNamespacePublicDependency() throws Exception {
      FileDescriptorProto fooProto =
          FileDescriptorProto.newBuilder()
              .setName("bar.proto")
              .setPackage("a.b.c.d.bar.shared")
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("MyEnum")
                      .addValue(EnumValueDescriptorProto.newBuilder().setName("BLAH").setNumber(1)))
              .build();
      FileDescriptorProto barProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addDependency("bar.proto")
              .setPackage("a.b.c.d.foo.shared")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("MyMessage")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                              .setTypeName("bar.shared.MyEnum")
                              .setName("MyField")
                              .setNumber(1)))
              .build();
      // translate and crosslink
      FileDescriptor fooFile =
          Descriptors.FileDescriptor.buildFrom(fooProto, new FileDescriptor[0]);
      FileDescriptor barFile =
          Descriptors.FileDescriptor.buildFrom(barProto, new FileDescriptor[] {fooFile});
      // verify resulting descriptors
      assertThat(barFile).isNotNull();
      List<Descriptor> msglist = barFile.getMessageTypes();
      assertThat(msglist).isNotNull();
      assertThat(msglist).hasSize(1);
      Descriptor desc = msglist.get(0);
      if (desc.getName().equals("MyMessage")) {
        assertThat(desc.getFields()).isNotNull();
        List<FieldDescriptor> fieldlist = desc.getFields();
        assertThat(fieldlist).isNotNull();
        assertThat(fieldlist).hasSize(1);
        FieldDescriptor field = fieldlist.get(0);
        assertThat(field.getType()).isSameInstanceAs(FieldDescriptor.Type.ENUM);
        assertThat(field.getEnumType().getName().equals("MyEnum")).isTrue();
        assertThat(field.getEnumType().getFile().getName().equals("bar.proto")).isTrue();
        assertThat(field.getEnumType().getFile().getPackage().equals("a.b.c.d.bar.shared"))
            .isTrue();
      }
    }

    @Test
    public void testDeepPublicDependencyChain() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("leaf.proto")
                  .setPackage("chain")
                  .addMessageType(DescriptorProto.newBuilder().setName("Leaf"))
                  .build(),
              new FileDescriptor[0]);
      // Building a chain of public imports is quadratic, so this chain is shorter than the others.
      for (int i = 0; i < 2000; i++) {
        file =
            FileDescriptor.buildFrom(
                FileDescriptorProto.newBuilder()
                    .setName("public_import_" + i + ".proto")
                    .addDependency(file.getName())
                    .addPublicDependency(0)
                    .build(),
                new FileDescriptor[] {file});
      }
      FileDescriptorProto topProto =
          FileDescriptorProto.newBuilder()
              .setName("top.proto")
              .addDependency(file.getName())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Top")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("leaf")
                              .setNumber(1)
                              .setTypeName(".chain.Leaf")))
              .build();
      FileDescriptor[] topDependencies = {file};

      // top.proto can only see leaf.proto through the whole chain of public imports.
      FileDescriptor top =
          startWithSmallStack(() -> FileDescriptor.buildFrom(topProto, topDependencies)).get();

      Descriptor leaf = top.findMessageTypeByName("Top").findFieldByName("leaf").getMessageType();
      assertThat(leaf.getFile().getName()).isEqualTo("leaf.proto");
    }

    /**
     * Starts {@code callable} on a thread that requests a small stack, which recursion over a long
     * import chain would overflow. The JVM may round the size up to a platform minimum.
     */
    private static <T> FutureTask<T> startWithSmallStack(Callable<T> callable) {
      FutureTask<T> task = new FutureTask<>(callable);
      new Thread(null, task, "small-stack", 128 * 1024).start();
      return task;
    }

    @Test
    public void testOneofDescriptor() throws Exception {
      Descriptor messageType = TestAllTypes.getDescriptor();
      FieldDescriptor field = messageType.findFieldByName("oneof_nested_message");
      OneofDescriptor oneofDescriptor = field.getContainingOneof();
      assertThat(oneofDescriptor).isNotNull();
      assertThat(messageType.findOneofByName("oneof_field")).isSameInstanceAs(oneofDescriptor);
      assertThat(messageType.findOneofByName("oneof_nested_message")).isNull();
      assertThat(messageType.getOneofs().get(0)).isSameInstanceAs(oneofDescriptor);
      assertThat(oneofDescriptor.getName()).isEqualTo("oneof_field");

      assertThat(oneofDescriptor.getFieldCount()).isEqualTo(7);
      assertThat(field).isSameInstanceAs(oneofDescriptor.getField(1));

      assertThat(oneofDescriptor.getFields()).hasSize(7);
      assertThat(field).isEqualTo(oneofDescriptor.getFields().get(1));
    }

    @Test
    public void testOneofDescriptorFieldCollision() throws Exception {
      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () ->
                  FileDescriptor.buildFrom(
                      FileDescriptorProto.newBuilder()
                          .setName("foo.proto")
                          .setPackage("foo")
                          .setSyntax("proto2")
                          .addMessageType(
                              DescriptorProto.newBuilder()
                                  .setName("Bar")
                                  .addField(
                                      FieldDescriptorProto.newBuilder()
                                          .setName("field1")
                                          .setNumber(1)
                                          .setOneofIndex(0)
                                          .setType(FieldDescriptorProto.Type.TYPE_INT32)
                                          .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                          .build())
                                  .addOneofDecl(
                                      OneofDescriptorProto.newBuilder().setName("field1").build())
                                  .build())
                          .build(),
                      new FileDescriptor[0]));
      assertThat(exception.getMessage()).contains("\"field1\" is already defined in \"foo.Bar\"");
    }

    @Test
    public void testMessageDescriptorExtensions() throws Exception {
      assertThat(TestAllTypes.getDescriptor().isExtendable()).isFalse();
      assertThat(TestAllExtensions.getDescriptor().isExtendable()).isTrue();
      assertThat(TestMultipleExtensionRanges.getDescriptor().isExtendable()).isTrue();

      assertThat(TestAllTypes.getDescriptor().isExtensionNumber(3)).isFalse();
      assertThat(TestAllExtensions.getDescriptor().isExtensionNumber(3)).isTrue();
      assertThat(TestMultipleExtensionRanges.getDescriptor().isExtensionNumber(42)).isTrue();
      assertThat(TestMultipleExtensionRanges.getDescriptor().isExtensionNumber(43)).isFalse();
      assertThat(TestMultipleExtensionRanges.getDescriptor().isExtensionNumber(4142)).isFalse();
      assertThat(TestMultipleExtensionRanges.getDescriptor().isExtensionNumber(4143)).isTrue();
    }

    @Test
    public void testReservedFields() {
      Descriptor d = TestReservedFields.getDescriptor();
      assertThat(d.isReservedNumber(2)).isTrue();
      assertThat(d.isReservedNumber(8)).isFalse();
      assertThat(d.isReservedNumber(9)).isTrue();
      assertThat(d.isReservedNumber(10)).isTrue();
      assertThat(d.isReservedNumber(11)).isTrue();
      assertThat(d.isReservedNumber(12)).isFalse();
      assertThat(d.isReservedName("foo")).isFalse();
      assertThat(d.isReservedName("bar")).isTrue();
      assertThat(d.isReservedName("baz")).isTrue();
    }

    @Test
    public void testReservedEnumFields() {
      EnumDescriptor d = TestReservedEnumFields.getDescriptor();
      assertThat(d.isReservedNumber(2)).isTrue();
      assertThat(d.isReservedNumber(8)).isFalse();
      assertThat(d.isReservedNumber(9)).isTrue();
      assertThat(d.isReservedNumber(10)).isTrue();
      assertThat(d.isReservedNumber(11)).isTrue();
      assertThat(d.isReservedNumber(12)).isFalse();
      assertThat(d.isReservedName("foo")).isFalse();
      assertThat(d.isReservedName("bar")).isTrue();
      assertThat(d.isReservedName("baz")).isTrue();
    }

    @Test
    public void testToString() {
      assertThat(
              UnittestProto.TestAllTypes.getDescriptor()
                  .findFieldByNumber(UnittestProto.TestAllTypes.OPTIONAL_UINT64_FIELD_NUMBER)
                  .toString())
          .isEqualTo("proto2_unittest.TestAllTypes.optional_uint64");
    }

    @Test
    public void testPackedEnumField() throws Exception {
      FileDescriptorProto fileDescriptorProto =
          FileDescriptorProto.newBuilder()
              .setName("foo.proto")
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("Enum")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder().setName("FOO").setNumber(1).build())
                      .build())
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Message")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("foo")
                              .setTypeName("Enum")
                              .setNumber(1)
                              .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                              .setOptions(
                                  DescriptorProtos.FieldOptions.newBuilder()
                                      .setPacked(true)
                                      .build())
                              .build())
                      .build())
              .build();
      FileDescriptor unused =
          Descriptors.FileDescriptor.buildFrom(fileDescriptorProto, new FileDescriptor[0]);
    }

    @Test
    public void testFieldJsonName() throws Exception {
      Descriptor d = TestJsonName.getDescriptor();
      assertThat(d.getFields()).hasSize(7);
      assertThat(d.getFields().get(0).getJsonName()).isEqualTo("fieldName1");
      assertThat(d.getFields().get(1).getJsonName()).isEqualTo("fieldName2");
      assertThat(d.getFields().get(2).getJsonName()).isEqualTo("FieldName3");
      assertThat(d.getFields().get(3).getJsonName()).isEqualTo("FieldName4");
      assertThat(d.getFields().get(4).getJsonName()).isEqualTo("FIELDNAME5");
      assertThat(d.getFields().get(5).getJsonName()).isEqualTo("@type");
      assertThat(d.getFields().get(6).getJsonName()).isEqualTo("fieldname7");
    }

    @Test
    public void testExtensionRenamesKeywords() {
      assertThat(NonNestedExtension.if_).isInstanceOf(GeneratedMessage.GeneratedExtension.class);
      assertThat(NestedExtension.MyNestedExtension.default_)
          .isInstanceOf(GeneratedMessage.GeneratedExtension.class);

      NonNestedExtension.MessageToBeExtended msg =
          NonNestedExtension.MessageToBeExtended.newBuilder()
              .setExtension(NonNestedExtension.if_, "!fi")
              .build();
      assertThat(msg.getExtension(NonNestedExtension.if_)).isEqualTo("!fi");

      msg =
          NonNestedExtension.MessageToBeExtended.newBuilder()
              .setExtension(NestedExtension.MyNestedExtension.default_, 8)
              .build();
      assertThat(msg.getExtension(NestedExtension.MyNestedExtension.default_).intValue())
          .isEqualTo(8);
    }

    @Test
    public void testDefaultDescriptorExtensionRange() throws Exception {
      assertThat(new Descriptor("default").isExtensionNumber(1)).isTrue();
    }

    @Test
    public void testGetOptionsStripsFeatures() {
      FieldDescriptor field =
          UnittestLegacyFeatures.TestEditionsMessage.getDescriptor()
              .findFieldByName("required_field");
      assertThat(field.getOptions().hasFeatures()).isFalse();
    }

    @Test
    public void testLegacyRequiredTransform() {
      Descriptor descriptor = UnittestLegacyFeatures.TestEditionsMessage.getDescriptor();
      assertThat(descriptor.findFieldByName("required_field").isRequired()).isTrue();
    }

    @Test
    public void testLegacyGroupTransform() {
      Descriptor descriptor = UnittestLegacyFeatures.TestEditionsMessage.getDescriptor();
      assertThat(descriptor.findFieldByName("delimited_field").getType())
          .isEqualTo(FieldDescriptor.Type.GROUP);
    }

    @Test
    public void testLegacyInferRequired() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setSyntax("proto2")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Foo")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("a")
                                  .setNumber(1)
                                  .setType(FieldDescriptorProto.Type.TYPE_INT32)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_REQUIRED)
                                  .build())
                          .build())
                  .build(),
              new FileDescriptor[0]);
      FieldDescriptor field = file.findMessageTypeByName("Foo").findFieldByName("a");
      assertThat(field.features.getFieldPresence())
          .isEqualTo(DescriptorProtos.FeatureSet.FieldPresence.LEGACY_REQUIRED);
    }

    @Test
    public void testLegacyInferGroup() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setSyntax("proto2")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Foo")
                          .addNestedType(
                              DescriptorProto.newBuilder().setName("OptionalGroup").build())
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("optionalgroup")
                                  .setNumber(1)
                                  .setType(FieldDescriptorProto.Type.TYPE_GROUP)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setTypeName("Foo.OptionalGroup")
                                  .build())
                          .build())
                  .build(),
              new FileDescriptor[0]);
      FieldDescriptor field = file.findMessageTypeByName("Foo").findFieldByName("optionalgroup");
      assertThat(field.features.getMessageEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.MessageEncoding.DELIMITED);
    }

    @Test
    public void testLegacyInferProto2Packed() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setSyntax("proto2")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Foo")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("a")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                                  .setType(FieldDescriptorProto.Type.TYPE_INT32)
                                  .setOptions(FieldOptions.newBuilder().setPacked(true).build())
                                  .build())
                          .build())
                  .build(),
              new FileDescriptor[0]);
      FieldDescriptor field = file.findMessageTypeByName("Foo").findFieldByName("a");
      assertThat(field.features.getRepeatedFieldEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.RepeatedFieldEncoding.PACKED);
    }

    @Test
    public void testLegacyInferProto3Expanded() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setSyntax("proto3")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Foo")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("a")
                                  .setNumber(1)
                                  .setType(FieldDescriptorProto.Type.TYPE_INT32)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                                  .setOptions(FieldOptions.newBuilder().setPacked(false).build())
                                  .build())
                          .build())
                  .build(),
              new FileDescriptor[0]);
      FieldDescriptor field = file.findMessageTypeByName("Foo").findFieldByName("a");
      assertThat(field.features.getRepeatedFieldEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.RepeatedFieldEncoding.EXPANDED);
    }

    @Test
    public void testLegacyInferProto2Utf8Validation() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setPackage("proto2_unittest")
                  .setSyntax("proto2")
                  .setOptions(FileOptions.newBuilder().setJavaStringCheckUtf8(true))
                  .build(),
              new FileDescriptor[0]);
      assertThat(file.features.getExtension(JavaFeaturesProto.java_).getUtf8Validation())
          .isEqualTo(JavaFeaturesProto.JavaFeatures.Utf8Validation.VERIFY);
    }

    @Test
    public void testProto2Defaults() throws Exception {
      FileDescriptor proto2File =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setPackage("proto2_unittest")
                  .setSyntax("proto2")
                  .build(),
              new FileDescriptor[0]);
      DescriptorProtos.FeatureSet features = proto2File.features;
      assertThat(features.getFieldPresence())
          .isEqualTo(DescriptorProtos.FeatureSet.FieldPresence.EXPLICIT);
      assertThat(features.getEnumType()).isEqualTo(DescriptorProtos.FeatureSet.EnumType.CLOSED);
      assertThat(features.getRepeatedFieldEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.RepeatedFieldEncoding.EXPANDED);
      assertThat(features.getUtf8Validation())
          .isEqualTo(DescriptorProtos.FeatureSet.Utf8Validation.NONE);
      assertThat(features.getMessageEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.MessageEncoding.LENGTH_PREFIXED);
      assertThat(features.getJsonFormat())
          .isEqualTo(DescriptorProtos.FeatureSet.JsonFormat.LEGACY_BEST_EFFORT);

      assertThat(features.getExtension(JavaFeaturesProto.java_).getLegacyClosedEnum()).isTrue();
      assertThat(features.getExtension(JavaFeaturesProto.java_).getUtf8Validation())
          .isEqualTo(JavaFeaturesProto.JavaFeatures.Utf8Validation.DEFAULT);
    }

    @Test
    public void testProto3Defaults() throws Exception {
      FileDescriptor proto3File =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("some/filename/some.proto")
                  .setPackage("proto3_unittest")
                  .setSyntax("proto3")
                  .build(),
              new FileDescriptor[0]);
      DescriptorProtos.FeatureSet features = proto3File.features;
      assertThat(features.getFieldPresence())
          .isEqualTo(DescriptorProtos.FeatureSet.FieldPresence.IMPLICIT);
      assertThat(features.getEnumType()).isEqualTo(DescriptorProtos.FeatureSet.EnumType.OPEN);
      assertThat(features.getRepeatedFieldEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.RepeatedFieldEncoding.PACKED);
      assertThat(features.getUtf8Validation())
          .isEqualTo(DescriptorProtos.FeatureSet.Utf8Validation.VERIFY);
      assertThat(features.getMessageEncoding())
          .isEqualTo(DescriptorProtos.FeatureSet.MessageEncoding.LENGTH_PREFIXED);

      assertThat(features.getExtension(JavaFeaturesProto.java_).getLegacyClosedEnum()).isFalse();
      assertThat(features.getExtension(JavaFeaturesProto.java_).getUtf8Validation())
          .isEqualTo(JavaFeaturesProto.JavaFeatures.Utf8Validation.DEFAULT);
    }

    @Test
    public void testProto3ExtensionPresence() {
      FileDescriptorProto.Builder file = FileDescriptorProto.newBuilder();

      assertThat(file.getOptions().hasExtension(Proto3FileExtensions.singularInt)).isFalse();
      assertThat(file.getOptions().getExtension(Proto3FileExtensions.singularInt)).isEqualTo(0);

      file.getOptionsBuilder().setExtension(Proto3FileExtensions.singularInt, 1);

      assertThat(file.getOptions().hasExtension(Proto3FileExtensions.singularInt)).isTrue();
      assertThat(file.getOptions().getExtension(Proto3FileExtensions.singularInt)).isEqualTo(1);
    }

    @Test
    public void testProto3ExtensionHasPresence() {
      assertThat(Proto3FileExtensions.singularInt.getDescriptor().hasPresence()).isTrue();
      assertThat(Proto3FileExtensions.repeatedInt.getDescriptor().hasPresence()).isFalse();
    }

    @Test
    public void testPackageNameLengthLimit() throws Exception {
      String okLen = repeatChar('a', 511);
      assertThat(
              FileDescriptor.buildFrom(
                  FileDescriptorProto.newBuilder()
                      .setName("ok_len.proto")
                      .setPackage(okLen)
                      .build(),
                  new FileDescriptor[0]))
          .isNotNull();

      FileDescriptorProto longPkgProto =
          FileDescriptorProto.newBuilder().setName("long.proto").setPackage(okLen + "a").build();
      DescriptorValidationException err =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(longPkgProto, new FileDescriptor[0]));
      assertThat(err).hasMessageThat().contains("exceeds limit of 511 characters");
    }

    @Test
    public void testPackageNamePeriodLimit() throws Exception {
      String okDots = dottedPackage(64);
      assertThat(
              FileDescriptor.buildFrom(
                  FileDescriptorProto.newBuilder()
                      .setName("ok_dots.proto")
                      .setPackage(okDots)
                      .build(),
                  new FileDescriptor[0]))
          .isNotNull();

      FileDescriptorProto deepPkgProto =
          FileDescriptorProto.newBuilder()
              .setName("deep.proto")
              .setPackage(dottedPackage(65))
              .build();
      DescriptorValidationException err =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(deepPkgProto, new FileDescriptor[0]));
      assertThat(err).hasMessageThat().contains("exceeds limit of 64 periods");
    }

    @Test
    public void testPackageNameLimitsPlaceholderTypeName() throws Exception {
      FileDescriptorProto placeholderProto =
          FileDescriptorProto.newBuilder()
              .setName("placeholder.proto")
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Holder")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("f")
                              .setNumber(1)
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                              .setTypeName("." + dottedPackage(65) + ".Missing")))
              .build();
      DescriptorValidationException err =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(placeholderProto, new FileDescriptor[0], true));
      assertThat(err).hasMessageThat().contains("exceeds limit of 64 periods");
    }

    private static String repeatChar(char c, int count) {
      StringBuilder sb = new StringBuilder(count);
      for (int i = 0; i < count; i++) {
        sb.append(c);
      }
      return sb.toString();
    }

    private static String dottedPackage(int periods) {
      StringBuilder sb = new StringBuilder(periods * 2 + 1);
      sb.append('a');
      for (int i = 0; i < periods; i++) {
        sb.append(".a");
      }
      return sb.toString();
    }
  }

  public static class MapEntryValidationTest {
    private static final String INVALID_ENTRY_ERROR =
        "map_entry should not be set explicitly. Use map<KeyType, ValueType> instead.";
    private static final String INVALID_KEY_ERROR =
        "Key in map fields cannot be enum, float/double, bytes or message types.";

    @Test
    public void testAcceptsValidEntry() throws Exception {
      FileDescriptor file =
          FileDescriptor.buildFrom(
              fileWithMapEntry(
                  DescriptorProto.newBuilder()
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("key")
                              .setNumber(1)
                              .setType(FieldDescriptorProto.Type.TYPE_STRING))
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("value")
                              .setNumber(2)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName(".Baz"))),
              new FileDescriptor[0]);

      assertThat(file.findMessageTypeByName("Foo").findFieldByName("bar").isMapField()).isTrue();
    }

    @Test
    public void testRejectsMissingValue() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsExtraField() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("extra")
                      .setNumber(3)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsMisnamedKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("k")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsMisnumberedKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(3)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsValueBeforeKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsRepeatedKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsRequiredValue() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setLabel(FieldDescriptorProto.Label.LABEL_REQUIRED)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsGroupValue() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_GROUP)
                      .setTypeName(".Foo")),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsNestedType() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addNestedType(DescriptorProto.newBuilder().setName("Nested")),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsNestedEnum() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("NestedEnum")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder().setName("ZERO").setNumber(0))),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsNestedExtension() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addExtension(
                  FieldDescriptorProto.newBuilder()
                      .setName("ext")
                      .setNumber(100)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)
                      .setExtendee(".Foo")),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsOneof() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)
                      .setOneofIndex(0))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addOneofDecl(OneofDescriptorProto.newBuilder().setName("oneof")),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsExtensionRange() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addExtensionRange(ExtensionRange.newBuilder().setStart(10).setEnd(20)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsMessageSetWireFormat() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32))
              .setOptions(MessageOptions.newBuilder().setMessageSetWireFormat(true)),
          INVALID_ENTRY_ERROR);
    }

    @Test
    public void testRejectsFloatKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_FLOAT))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_KEY_ERROR);
    }

    @Test
    public void testRejectsDoubleKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_DOUBLE))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_KEY_ERROR);
    }

    @Test
    public void testRejectsBytesKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_BYTES))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_KEY_ERROR);
    }

    @Test
    public void testRejectsMessageKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                      .setTypeName(".Foo"))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_KEY_ERROR);
    }

    @Test
    public void testRejectsEnumKey() {
      assertRejected(
          DescriptorProto.newBuilder()
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("key")
                      .setNumber(1)
                      .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                      .setTypeName(".Baz"))
              .addField(
                  FieldDescriptorProto.newBuilder()
                      .setName("value")
                      .setNumber(2)
                      .setType(FieldDescriptorProto.Type.TYPE_INT32)),
          INVALID_KEY_ERROR);
    }

    private static void assertRejected(DescriptorProto.Builder entry, String error) {
      FileDescriptorProto fileProto = fileWithMapEntry(entry);
      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]));
      assertThat(exception).hasMessageThat().isEqualTo("Foo.BarEntry: " + error);
    }

    private static FileDescriptorProto fileWithMapEntry(DescriptorProto.Builder entry) {
      entry.setName("BarEntry").getOptionsBuilder().setMapEntry(true);
      return FileDescriptorProto.newBuilder()
          .setName("map_entry.proto")
          .addEnumType(
              EnumDescriptorProto.newBuilder()
                  .setName("Baz")
                  .addValue(EnumValueDescriptorProto.newBuilder().setName("BAZ_ZERO").setNumber(0)))
          .addMessageType(
              DescriptorProto.newBuilder()
                  .setName("Foo")
                  .addField(
                      FieldDescriptorProto.newBuilder()
                          .setName("bar")
                          .setNumber(1)
                          .setLabel(FieldDescriptorProto.Label.LABEL_REPEATED)
                          .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                          .setTypeName(".Foo.BarEntry"))
                  .addNestedType(entry))
          .build();
    }
  }

  public static class FeatureInheritanceTest {
    FileDescriptorProto.Builder fileProto;
    FieldDescriptorProto.Builder topExtensionProto;
    EnumDescriptorProto.Builder topEnumProto;
    EnumValueDescriptorProto.Builder enumValueProto;
    DescriptorProto.Builder topMessageProto;
    FieldDescriptorProto.Builder fieldProto;
    FieldDescriptorProto.Builder nestedExtensionProto;
    DescriptorProto.Builder nestedMessageProto;
    EnumDescriptorProto.Builder nestedEnumProto;
    OneofDescriptorProto.Builder oneofProto;
    FieldDescriptorProto.Builder oneofFieldProto;
    ServiceDescriptorProto.Builder serviceProto;
    MethodDescriptorProto.Builder methodProto;

    @Before
    public void setUp() {
      FeatureSetDefaults.Builder defaults = Descriptors.getJavaEditionDefaults().toBuilder();
      for (FeatureSetEditionDefault.Builder editionDefaults : defaults.getDefaultsBuilderList()) {
        setTestFeature(editionDefaults.getOverridableFeaturesBuilder(), 1);
      }
      Descriptors.setTestJavaEditionDefaults(defaults.build());

      this.fileProto =
          DescriptorProtos.FileDescriptorProto.newBuilder()
              .setName("some/filename/some.proto")
              .setPackage("proto2_unittest")
              .setEdition(DescriptorProtos.Edition.EDITION_2023)
              .setSyntax("editions");

      this.topExtensionProto =
          this.fileProto
              .addExtensionBuilder()
              .setName("top_extension")
              .setNumber(10)
              .setType(FieldDescriptorProto.Type.TYPE_INT32)
              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
              .setExtendee(".proto2_unittest.TopMessage");

      this.topEnumProto = this.fileProto.addEnumTypeBuilder().setName("TopEnum");
      this.enumValueProto = this.topEnumProto.addValueBuilder().setName("TOP_VALUE").setNumber(0);

      this.topMessageProto =
          this.fileProto
              .addMessageTypeBuilder()
              .setName("TopMessage")
              .addExtensionRange(ExtensionRange.newBuilder().setStart(10).setEnd(20).build());

      this.fieldProto =
          this.topMessageProto
              .addFieldBuilder()
              .setName("field")
              .setNumber(1)
              .setType(FieldDescriptorProto.Type.TYPE_INT32)
              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL);
      this.nestedExtensionProto =
          this.topMessageProto
              .addExtensionBuilder()
              .setName("nested_extension")
              .setNumber(11)
              .setType(FieldDescriptorProto.Type.TYPE_INT32)
              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
              .setExtendee(".proto2_unittest.TopMessage");
      this.nestedMessageProto =
          this.topMessageProto.addNestedTypeBuilder().setName("NestedMessage");
      this.nestedEnumProto =
          this.topMessageProto
              .addEnumTypeBuilder()
              .setName("NestedEnum")
              .addValue(EnumValueDescriptorProto.newBuilder().setName("NESTED_VALUE").setNumber(0));
      this.oneofProto = this.topMessageProto.addOneofDeclBuilder().setName("Oneof");
      this.oneofFieldProto =
          this.topMessageProto
              .addFieldBuilder()
              .setName("oneof_field")
              .setNumber(2)
              .setType(FieldDescriptorProto.Type.TYPE_INT32)
              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
              .setOneofIndex(0);
      this.serviceProto = this.fileProto.addServiceBuilder().setName("TestService");
      this.methodProto =
          this.serviceProto
              .addMethodBuilder()
              .setName("CallMethod")
              .setInputType(".proto2_unittest.TopMessage")
              .setOutputType(".proto2_unittest.TopMessage");
    }

    void setTestFeature(DescriptorProtos.FeatureSet.Builder features, int value) {
      features.setExtension(
          UnittestFeatures.test,
          features.getExtension(UnittestFeatures.test).toBuilder()
              .setMultipleFeature(EnumFeature.forNumber(value))
              .build());
    }

    int getTestFeature(DescriptorProtos.FeatureSet features) {
      return features.getExtension(UnittestFeatures.test).getMultipleFeature().getNumber();
    }

    FileDescriptor buildFrom(FileDescriptorProto fileProto) throws Exception {
      return FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);
    }

    @Test
    public void testFileDefaults() throws Exception {
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.features)).isEqualTo(1);
    }

    @Test
    public void testFileOverrides() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.features)).isEqualTo(3);
    }

    @Test
    public void testFileMessageInherit() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).features)).isEqualTo(3);
    }

    @Test
    public void testFileMessageOverride() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).features)).isEqualTo(5);
    }

    @Test
    public void testFileEnumInherit() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getEnumTypes().get(0).features)).isEqualTo(3);
    }

    @Test
    public void testFileEnumOverride() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(topEnumProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getEnumTypes().get(0).features)).isEqualTo(5);
    }

    @Test
    public void testFileExtensionInherit() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getExtensions().get(0).features)).isEqualTo(3);
    }

    @Test
    public void testFileExtensionOverride() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(topExtensionProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getExtensions().get(0).features)).isEqualTo(5);
    }

    @Test
    public void testFileServiceInherit() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getServices().get(0).features)).isEqualTo(3);
    }

    @Test
    public void testFileServiceOverride() throws Exception {
      setTestFeature(fileProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(serviceProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getServices().get(0).features)).isEqualTo(5);
    }

    @Test
    public void testMessageFieldInherit() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getFields().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testMessageFieldOverride() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(fieldProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getFields().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testMessageEnumInherit() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getEnumTypes().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testMessageEnumOverride() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(nestedEnumProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getEnumTypes().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testMessageMessageInherit() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(descriptor.getMessageTypes().get(0).getNestedTypes().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testMessageMessageOverride() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(nestedMessageProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(descriptor.getMessageTypes().get(0).getNestedTypes().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testMessageExtensionInherit() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(descriptor.getMessageTypes().get(0).getExtensions().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testMessageExtensionOverride() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(nestedExtensionProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(descriptor.getMessageTypes().get(0).getExtensions().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testMessageOneofInherit() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getOneofs().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testMessageOneofOverride() throws Exception {
      setTestFeature(topMessageProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(oneofProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getMessageTypes().get(0).getOneofs().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testOneofFieldInherit() throws Exception {
      setTestFeature(oneofProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(
                  descriptor
                      .getMessageTypes()
                      .get(0)
                      .getOneofs()
                      .get(0)
                      .getFields()
                      .get(0)
                      .features))
          .isEqualTo(3);
    }

    @Test
    public void testOneofFieldOverride() throws Exception {
      setTestFeature(oneofProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(oneofFieldProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(
              getTestFeature(
                  descriptor
                      .getMessageTypes()
                      .get(0)
                      .getOneofs()
                      .get(0)
                      .getFields()
                      .get(0)
                      .features))
          .isEqualTo(5);
    }

    @Test
    public void testEnumValueInherit() throws Exception {
      setTestFeature(topEnumProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getEnumTypes().get(0).getValues().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testEnumValueOverride() throws Exception {
      setTestFeature(topEnumProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(enumValueProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getEnumTypes().get(0).getValues().get(0).features))
          .isEqualTo(5);
    }

    @Test
    public void testServiceMethodInherit() throws Exception {
      setTestFeature(serviceProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getServices().get(0).getMethods().get(0).features))
          .isEqualTo(3);
    }

    @Test
    public void testServiceMethodOverride() throws Exception {
      setTestFeature(serviceProto.getOptionsBuilder().getFeaturesBuilder(), 3);
      setTestFeature(methodProto.getOptionsBuilder().getFeaturesBuilder(), 5);
      FileDescriptor descriptor = buildFrom(fileProto.build());
      assertThat(getTestFeature(descriptor.getServices().get(0).getMethods().get(0).features))
          .isEqualTo(5);
    }
  }

  public static class FileDescriptorTablesTest {
    @Test
    public void testEmptyFrozenTableAndNullLookups() throws Exception {
      FileDescriptor emptyFrozen =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder().setName("dummy.proto").build(),
              new FileDescriptor[0]);
      assertThat(emptyFrozen.tables.isUsingFallbackMap()).isFalse();
      assertThat(emptyFrozen.tables.findSymbol(null)).isNull();
      assertThat(emptyFrozen.tables.findSymbol(null, FileDescriptorTables.SearchFilter.TYPES_ONLY))
          .isNull();
      assertThat(
              emptyFrozen.tables.findSymbol(
                  null, FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
          .isNull();

      FileDescriptorTables.Builder builder =
          new FileDescriptorTables.Builder(new FileDescriptor[0], false);
      assertThat(builder.findSymbol(null)).isNull();
      assertThat(builder.findSymbol("missing")).isNull();

      FileDescriptorTables zeroEntryFrozen = builder.freeze();
      assertThat(zeroEntryFrozen.isUsingFallbackMap()).isFalse();
      assertThat(zeroEntryFrozen.findSymbol(null)).isNull();
      assertThat(zeroEntryFrozen.findSymbol("missing")).isNull();
      assertThat(zeroEntryFrozen.findSymbol("", FileDescriptorTables.SearchFilter.ALL_SYMBOLS))
          .isNull();
    }

    @Test
    public void testFrozenBuilderThrowsOnPostFreezeAccess() throws Exception {
      FileDescriptor emptyFrozen =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder().setName("dummy.proto").build(),
              new FileDescriptor[0]);
      FileDescriptorTables.Builder builder =
          new FileDescriptorTables.Builder(new FileDescriptor[0], false);
      FileDescriptorTables unused = builder.freeze();

      assertThrows(IllegalStateException.class, () -> builder.freeze());
      assertThrows(IllegalStateException.class, () -> builder.addPackage("pkg", emptyFrozen));
      assertThrows(IllegalStateException.class, () -> builder.addSymbol(emptyFrozen));
      assertThrows(IllegalStateException.class, () -> builder.findSymbol("Foo"));
      assertThrows(
          IllegalStateException.class,
          () ->
              builder.lookupSymbol(
                  "Foo", emptyFrozen, FileDescriptorTables.SearchFilter.TYPES_ONLY, false));
    }

    @Test
    public void testLookupAcrossSizeBoundaries() throws Exception {
      // With 1 package symbol ("size_test"), messageCounts exercise n = 1, 2, 4 (linear scan),
      // n = 5, 8 (first power-of-2 table of 16 slots), and n = 9, 16, 87, 1000 (larger tables).
      int[] messageCounts = {0, 1, 3, 4, 7, 8, 15, 86, 999};
      for (int count : messageCounts) {
        FileDescriptorProto.Builder fileProto =
            FileDescriptorProto.newBuilder()
                .setName("size_" + count + ".proto")
                .setPackage("size_test");
        for (int i = 0; i < count; i++) {
          fileProto.addMessageType(DescriptorProto.newBuilder().setName("Msg" + i));
        }

        FileDescriptor file = FileDescriptor.buildFrom(fileProto.build(), new FileDescriptor[0]);
        assertThat(file.tables.isUsingFallbackMap()).isFalse();
        assertThat(file.tables.findSymbol(null)).isNull();
        assertThat(
                file.tables.findSymbol("size_test", FileDescriptorTables.SearchFilter.TYPES_ONLY))
            .isNull();
        assertThat(
                file.tables.findSymbol(
                    "size_test", FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
            .isNotNull();
        assertThat(
                file.tables.findSymbol("size_test", FileDescriptorTables.SearchFilter.ALL_SYMBOLS))
            .isNotNull();
        assertThat(file.findMessageTypeByName("NonExistent")).isNull();
        assertThat(file.findEnumTypeByName("Msg0")).isNull();

        for (int i = 0; i < count; i++) {
          Descriptor msg = file.findMessageTypeByName("Msg" + i);
          assertWithMessage("count=%s, index=%s", count, i).that(msg).isNotNull();
          assertThat(msg.getFullName()).isEqualTo("size_test.Msg" + i);
        }
        if (count > 0) {
          assertThat(
                  file.tables.findSymbol(
                      "size_test.Msg0", FileDescriptorTables.SearchFilter.TYPES_ONLY))
              .isNotNull();
          assertThat(
                  file.tables.findSymbol(
                      "size_test.Msg0", FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
              .isNotNull();
        }
      }
    }

    @Test
    public void testLookupBeyond65535Symbols() throws Exception {
      // 70 messages x 1,000 fields = 70,071 symbols (> 65,535).
      int messageCount = 70;
      int fieldsPerMessage = 1000;
      FileDescriptorProto.Builder fileProto =
          FileDescriptorProto.newBuilder().setName("huge.proto").setPackage("huge_pkg");
      for (int m = 0; m < messageCount; m++) {
        DescriptorProto.Builder msg = DescriptorProto.newBuilder().setName("M" + m);
        for (int f = 0; f < fieldsPerMessage; f++) {
          msg.addField(
              FieldDescriptorProto.newBuilder()
                  .setName("f_" + f)
                  .setNumber(f + 1)
                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                  .setType(FieldDescriptorProto.Type.TYPE_INT32));
        }
        fileProto.addMessageType(msg);
      }

      FileDescriptor file = FileDescriptor.buildFrom(fileProto.build(), new FileDescriptor[0]);
      assertThat(file.tables.isUsingFallbackMap()).isFalse();
      assertThat(file.tables.findSymbol(null)).isNull();
      for (int m = 0; m < messageCount; m++) {
        Descriptor msg = file.findMessageTypeByName("M" + m);
        assertThat(msg).isNotNull();
        assertThat(msg.findFieldByName("f_0").getNumber()).isEqualTo(1);
        assertThat(msg.findFieldByName("f_500").getNumber()).isEqualTo(501);
        assertThat(msg.findFieldByName("f_999").getNumber()).isEqualTo(1000);
        assertThat(msg.findFieldByName("f_1000")).isNull();
      }
      assertThat(file.findMessageTypeByName("M70")).isNull();
    }

    @Test
    public void testHashCollisionChainsAndArrayWrapAround() throws Exception {
      // "Aa" and "BB" share the exact same String.hashCode(). Package "wrap_5" puts all 32
      // 5-pair colliding full names at slot 28 of a 32-slot table (n = 16 -> tableSize = 32),
      // so inserting 14 colliding fields wraps past the end of the array without exceeding
      // MAX_LINEAR_PROBES.
      List<String> collidingNames = buildCollidingNames(5);
      FileDescriptorProto fileProto =
          buildCollidingFieldsFileProto(
              "wrap.proto", "wrap_5", "Msg", collidingNames.subList(0, 14));

      FileDescriptor file = FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);

      assertThat(file.tables.isUsingFallbackMap()).isFalse();

      Descriptor descriptor = file.findMessageTypeByName("Msg");
      assertThat(descriptor).isNotNull();
      for (int i = 0; i < 14; i++) {
        FieldDescriptor field = descriptor.findFieldByName(collidingNames.get(i));
        assertWithMessage("collision field %s", i).that(field).isNotNull();
        assertThat(field.getNumber()).isEqualTo(i + 1);
      }
      for (int i = 14; i < collidingNames.size(); i++) {
        assertWithMessage("colliding miss %s", i)
            .that(descriptor.findFieldByName(collidingNames.get(i)))
            .isNull();
      }
    }

    @Test
    public void testHashFloodingFallbackToMap() throws Exception {
      // 7 pairs of "Aa"/"BB" yield 128 distinct valid proto identifier names with identical
      // String.hashCode(). Inserting 64 colliding fields exceeds MAX_LINEAR_PROBES and triggers the
      // HashMap fallback.
      List<String> collidingNames = buildCollidingNames(7);
      FileDescriptorProto fileProto =
          buildCollidingFieldsFileProto(
              "flood.proto", "flood", "Msg", collidingNames.subList(0, 64));

      FileDescriptor file = FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);

      FileDescriptorTables frozen = file.tables;
      assertThat(frozen.isUsingFallbackMap()).isTrue();
      assertThat(frozen.findSymbol(null)).isNull();
      assertThat(frozen.findSymbol("flood", FileDescriptorTables.SearchFilter.TYPES_ONLY)).isNull();
      assertThat(frozen.findSymbol("flood", FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
          .isNotNull();

      Descriptor descriptor = file.findMessageTypeByName("Msg");
      assertThat(descriptor).isNotNull();
      for (int i = 0; i < 64; i++) {
        FieldDescriptor field = descriptor.findFieldByName(collidingNames.get(i));
        assertWithMessage("colliding hit %s", i).that(field).isNotNull();
        assertThat(field.getNumber()).isEqualTo(i + 1);
      }
      for (int i = 64; i < collidingNames.size(); i++) {
        assertWithMessage("colliding miss %s", i)
            .that(descriptor.findFieldByName(collidingNames.get(i)))
            .isNull();
      }
      assertThat(descriptor.findFieldByName("nonexistent")).isNull();
    }

    @Test
    public void testCrossFileLookupWhenDependencyUsesFallbackMap() throws Exception {
      // Build a dependency whose FileDescriptorTables falls back to HashMap due to hash flooding
      // (64 top-level messages with identical String.hashCode()).
      List<String> collidingNames = buildCollidingNames(7);

      FileDescriptorProto.Builder depProto =
          FileDescriptorProto.newBuilder().setName("flood_dep.proto").setPackage("flood_dep");
      for (int i = 0; i < 64; i++) {
        depProto.addMessageType(DescriptorProto.newBuilder().setName(collidingNames.get(i)));
      }
      FileDescriptor depFile = FileDescriptor.buildFrom(depProto.build(), new FileDescriptor[0]);
      assertThat(depFile.tables.isUsingFallbackMap()).isTrue();

      // Consumer 1: small linear-scan table (n <= 4) referencing colliding types from depFile.
      FileDescriptor smallConsumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("small_consumer.proto")
                  .setPackage("small_c")
                  .addDependency("flood_dep.proto")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("SmallHolder")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("ref0")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                                  .setTypeName(".flood_dep." + collidingNames.get(0))))
                  .build(),
              new FileDescriptor[] {depFile});
      assertThat(smallConsumer.tables.isUsingFallbackMap()).isFalse();
      assertThat(
              smallConsumer
                  .findMessageTypeByName("SmallHolder")
                  .findFieldByName("ref0")
                  .getMessageType())
          .isSameInstanceAs(depFile.findMessageTypeByName(collidingNames.get(0)));

      // Consumer 2: open-addressed table (n > 4) referencing multiple colliding types from depFile.
      DescriptorProto.Builder openHolder = DescriptorProto.newBuilder().setName("OpenHolder");
      for (int i = 0; i < 8; i++) {
        openHolder.addField(
            FieldDescriptorProto.newBuilder()
                .setName("f" + i)
                .setNumber(i + 1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                .setTypeName(".flood_dep." + collidingNames.get(i * 7)));
      }
      FileDescriptor openConsumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("open_consumer.proto")
                  .setPackage("open_c")
                  .addDependency("flood_dep.proto")
                  .addMessageType(openHolder)
                  .build(),
              new FileDescriptor[] {depFile});
      assertThat(openConsumer.tables.isUsingFallbackMap()).isFalse();
      for (int i = 0; i < 8; i++) {
        assertThat(
                openConsumer
                    .findMessageTypeByName("OpenHolder")
                    .findFieldByName("f" + i)
                    .getMessageType())
            .isSameInstanceAs(depFile.findMessageTypeByName(collidingNames.get(i * 7)));
      }

      // Post-freeze cross-file lookups through both linear-scan and open-addressed consumers into
      // the HashMap-backed dependency must return exact hits and nulls for colliding misses.
      for (FileDescriptor consumer : new FileDescriptor[] {smallConsumer, openConsumer}) {
        for (int i = 0; i < 64; i++) {
          String fullName = "flood_dep." + collidingNames.get(i);
          assertWithMessage("hit %s via %s", i, consumer.getName())
              .that(
                  consumer.tables.findSymbol(
                      fullName, FileDescriptorTables.SearchFilter.TYPES_ONLY))
              .isSameInstanceAs(depFile.findMessageTypeByName(collidingNames.get(i)));
        }
        for (int i = 64; i < collidingNames.size(); i++) {
          String fullName = "flood_dep." + collidingNames.get(i);
          assertWithMessage("miss %s via %s", i, consumer.getName())
              .that(
                  consumer.tables.findSymbol(
                      fullName, FileDescriptorTables.SearchFilter.ALL_SYMBOLS))
              .isNull();
        }
        assertThat(
                consumer.tables.findSymbol(
                    "flood_dep", FileDescriptorTables.SearchFilter.TYPES_ONLY))
            .isNull();
        assertThat(
                consumer.tables.findSymbol(
                    "flood_dep", FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
            .isNotNull();
      }
    }

    @Test
    public void testPackageShadowingThrows() throws Exception {
      FileDescriptor depFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("dep.proto")
                  .setPackage("alpha.beta")
                  .addMessageType(DescriptorProto.newBuilder().setName("DepMsg"))
                  .build(),
              new FileDescriptor[0]);

      // A message whose full name conflicts with an imported dependency's package must fail.
      FileDescriptorProto conflictingWithDepPackage =
          FileDescriptorProto.newBuilder()
              .setName("conflict.proto")
              .setPackage("alpha")
              .addDependency("dep.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("beta"))
              .build();
      DescriptorValidationException pkgConflict =
          assertThrows(
              DescriptorValidationException.class,
              () ->
                  FileDescriptor.buildFrom(
                      conflictingWithDepPackage, new FileDescriptor[] {depFile}));
      assertThat(pkgConflict)
          .hasMessageThat()
          .contains("\"alpha.beta\" is already defined in file \"dep.proto\"");
    }

    @Test
    public void testDuplicateSymbolErrorsThrow() {
      FileDescriptorProto dupTopLevel =
          FileDescriptorProto.newBuilder()
              .setName("dup_top.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("Dup"))
              .addMessageType(DescriptorProto.newBuilder().setName("Dup"))
              .build();
      DescriptorValidationException dupTopErr =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(dupTopLevel, new FileDescriptor[0]));
      assertThat(dupTopErr).hasMessageThat().contains("\"Dup\" is already defined.");

      FileDescriptorProto dupInPkg =
          FileDescriptorProto.newBuilder()
              .setName("dup_pkg.proto")
              .setPackage("my_pkg")
              .addMessageType(DescriptorProto.newBuilder().setName("Dup"))
              .addMessageType(DescriptorProto.newBuilder().setName("Dup"))
              .build();
      DescriptorValidationException dupPkgErr =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(dupInPkg, new FileDescriptor[0]));
      assertThat(dupPkgErr).hasMessageThat().contains("\"Dup\" is already defined in \"my_pkg\".");
    }

    @Test
    public void testOverlappingDependencyPackagesAndDuplicateDepDeduplicated() throws Exception {
      FileDescriptor depFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("dep.proto")
                  .setPackage("alpha.beta")
                  .addMessageType(DescriptorProto.newBuilder().setName("DepMsg"))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptor depFile2 =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("dep2.proto")
                  .setPackage("alpha.gamma")
                  .addMessageType(DescriptorProto.newBuilder().setName("DepMsg2"))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptor consumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("consumer.proto")
                  .setPackage("alpha.delta")
                  .addDependency("dep.proto")
                  .addDependency("dep2.proto")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("UseBoth")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("f1")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                                  .setTypeName("beta.DepMsg"))
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("f2")
                                  .setNumber(2)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                                  .setTypeName("gamma.DepMsg2")))
                  .build(),
              // Pass duplicate depFile references to verify identity deduplication.
              new FileDescriptor[] {depFile, depFile, depFile2});
      Descriptor useBoth = consumer.findMessageTypeByName("UseBoth");
      assertThat(useBoth.findFieldByName("f1").getMessageType().getFullName())
          .isEqualTo("alpha.beta.DepMsg");
      assertThat(useBoth.findFieldByName("f2").getMessageType().getFullName())
          .isEqualTo("alpha.gamma.DepMsg2");
    }

    @Test
    public void testPostFreezeFindSymbolDoesNotLeakHiddenTransitiveDependencies() throws Exception {
      FileDescriptor leaf =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("leaf.proto")
                  .addMessageType(DescriptorProto.newBuilder().setName("LeafMsg"))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptor mid =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("mid.proto")
                  .addDependency("leaf.proto")
                  .build(),
              new FileDescriptor[] {leaf});
      FileDescriptor consumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("consumer.proto")
                  .addDependency("mid.proto")
                  .build(),
              new FileDescriptor[] {mid});
      assertThat(consumer.tables.findSymbol("LeafMsg")).isNull();
    }

    @Test
    public void testPostFreezeFindSymbolExposesPublicTransitiveDependencies() throws Exception {
      FileDescriptor leaf =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("leaf.proto")
                  .addMessageType(DescriptorProto.newBuilder().setName("LeafMsg"))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptor publicMid =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("public_mid.proto")
                  .addDependency("leaf.proto")
                  .addPublicDependency(0)
                  .build(),
              new FileDescriptor[] {leaf});
      FileDescriptor publicConsumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("public_consumer.proto")
                  .addDependency("public_mid.proto")
                  .build(),
              new FileDescriptor[] {publicMid});
      assertThat(publicConsumer.tables.findSymbol("LeafMsg"))
          .isSameInstanceAs(leaf.findMessageTypeByName("LeafMsg"));
    }

    @Test
    public void testFindSymbolFilterMismatchLocallyFallsThroughToDependency() throws Exception {
      FileDescriptor dep =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("dep.proto")
                  .addMessageType(DescriptorProto.newBuilder().setName("Foo"))
                  .build(),
              new FileDescriptor[0]);
      FileDescriptor consumer =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("consumer.proto")
                  .setPackage("Foo")
                  .addDependency("dep.proto")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Holder")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("f")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                                  .setTypeName(".Foo")))
                  .build(),
              new FileDescriptor[] {dep});
      assertThat(consumer.tables.findSymbol("Foo", FileDescriptorTables.SearchFilter.TYPES_ONLY))
          .isSameInstanceAs(dep.findMessageTypeByName("Foo"));
    }

    @Test
    public void testSameFileAndCrossFileEnumDefaults() throws Exception {
      // Exercises findValueByName during crossLink() on BOTH the builder table (same-file enum)
      // and a frozen dependency table (imported enum).
      FileDescriptor depFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("dep_enum.proto")
                  .setPackage("dep")
                  .addEnumType(
                      EnumDescriptorProto.newBuilder()
                          .setName("DepEnum")
                          .addValue(
                              EnumValueDescriptorProto.newBuilder()
                                  .setName("DEP_ONE")
                                  .setNumber(1)))
                  .build(),
              new FileDescriptor[0]);

      FileDescriptor mainFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("main.proto")
                  .setPackage("main_pkg")
                  .addDependency("dep_enum.proto")
                  .addEnumType(
                      EnumDescriptorProto.newBuilder()
                          .setName("LocalEnum")
                          .addValue(
                              EnumValueDescriptorProto.newBuilder()
                                  .setName("LOCAL_ZERO")
                                  .setNumber(0))
                          .addValue(
                              EnumValueDescriptorProto.newBuilder()
                                  .setName("LOCAL_TWO")
                                  .setNumber(2)))
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Holder")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("local_enum")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                                  .setTypeName("LocalEnum")
                                  .setDefaultValue("LOCAL_TWO"))
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("dep_enum")
                                  .setNumber(2)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                                  .setTypeName(".dep.DepEnum")
                                  .setDefaultValue("DEP_ONE")))
                  .addService(
                      ServiceDescriptorProto.newBuilder()
                          .setName("Svc")
                          .addMethod(
                              MethodDescriptorProto.newBuilder()
                                  .setName("Call")
                                  .setInputType("Holder")
                                  .setOutputType("Holder")))
                  .build(),
              new FileDescriptor[] {depFile});

      assertThat(mainFile.tables.isUsingFallbackMap()).isFalse();
      assertThat(mainFile.tables.findSymbol(null)).isNull();
      assertThat(
              mainFile.tables.findSymbol(
                  "dep.DepEnum", FileDescriptorTables.SearchFilter.TYPES_ONLY))
          .isSameInstanceAs(depFile.findEnumTypeByName("DepEnum"));
      assertThat(mainFile.tables.findSymbol("dep", FileDescriptorTables.SearchFilter.TYPES_ONLY))
          .isNull();
      assertThat(
              mainFile.tables.findSymbol("dep", FileDescriptorTables.SearchFilter.AGGREGATES_ONLY))
          .isNotNull();
      Descriptor holder = mainFile.findMessageTypeByName("Holder");
      assertThat(holder.findFieldByName("local_enum").getDefaultValue())
          .isSameInstanceAs(mainFile.findEnumTypeByName("LocalEnum").findValueByName("LOCAL_TWO"));
      assertThat(holder.findFieldByName("dep_enum").getDefaultValue())
          .isSameInstanceAs(depFile.findEnumTypeByName("DepEnum").findValueByName("DEP_ONE"));

      ServiceDescriptor svc = mainFile.findServiceByName("Svc");
      MethodDescriptor method = svc.findMethodByName("Call");
      assertThat(method.getInputType()).isSameInstanceAs(holder);
      assertThat(method.getOutputType()).isSameInstanceAs(holder);
    }

    @Test
    public void testPlaceholderDependenciesFreezeCleanly() throws Exception {
      FileDescriptor mainFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("main_placeholder.proto")
                  .setPackage("main_pkg")
                  .addDependency("missing.proto")
                  .addMessageType(
                      DescriptorProto.newBuilder()
                          .setName("Holder")
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("missing_msg")
                                  .setNumber(1)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_MESSAGE)
                                  .setTypeName(".unknown.MissingMsg"))
                          .addField(
                              FieldDescriptorProto.newBuilder()
                                  .setName("missing_enum")
                                  .setNumber(2)
                                  .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                                  .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                                  .setTypeName(".unknown.MissingEnum")))
                  .build(),
              new FileDescriptor[0],
              /* allowUnknownDependencies= */ true);

      Descriptor holder = mainFile.findMessageTypeByName("Holder");
      FileDescriptor placeholderMsgFile =
          holder.findFieldByName("missing_msg").getMessageType().getFile();
      FileDescriptor placeholderEnumFile =
          holder.findFieldByName("missing_enum").getEnumType().getFile();
      assertThat(placeholderMsgFile.isPlaceholder()).isTrue();
      assertThat(placeholderMsgFile.tables.isUsingFallbackMap()).isFalse();
      assertThat(placeholderMsgFile.findMessageTypeByName("MissingMsg")).isNull();
      assertThat(placeholderEnumFile.isPlaceholder()).isTrue();
      assertThat(placeholderEnumFile.tables.isUsingFallbackMap()).isFalse();
      assertThat(placeholderEnumFile.findEnumTypeByName("MissingEnum")).isNull();
    }

    @Test
    public void testUnknownSameFileEnumDefaultValueThrows() {
      FileDescriptorProto fileProto =
          FileDescriptorProto.newBuilder()
              .setName("bad_enum_default.proto")
              .setPackage("bad_default")
              .addEnumType(
                  EnumDescriptorProto.newBuilder()
                      .setName("LocalEnum")
                      .addValue(
                          EnumValueDescriptorProto.newBuilder().setName("LOCAL_ZERO").setNumber(0)))
              .addMessageType(
                  DescriptorProto.newBuilder()
                      .setName("Holder")
                      .addField(
                          FieldDescriptorProto.newBuilder()
                              .setName("enum_field")
                              .setNumber(1)
                              .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                              .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                              .setTypeName("LocalEnum")
                              .setDefaultValue("NO_SUCH_VALUE")))
              .build();

      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]));
      assertThat(exception)
          .hasMessageThat()
          .contains("Unknown enum default value: \"NO_SUCH_VALUE\"");
    }

    @Test
    public void testAddPackageConflictsWithExistingSymbol() throws Exception {
      FileDescriptor msgFile =
          FileDescriptor.buildFrom(
              FileDescriptorProto.newBuilder()
                  .setName("conflict.proto")
                  .addMessageType(DescriptorProto.newBuilder().setName("Conflict"))
                  .build(),
              new FileDescriptor[0]);
      Descriptor conflictMsg = msgFile.findMessageTypeByName("Conflict");

      FileDescriptorTables.Builder builder =
          new FileDescriptorTables.Builder(new FileDescriptor[0], false);
      builder.addSymbol(conflictMsg);

      DescriptorValidationException exception =
          assertThrows(
              DescriptorValidationException.class,
              () -> builder.addPackage("Conflict.sub", msgFile));
      assertThat(exception)
          .hasMessageThat()
          .contains(
              "\"Conflict\" is already defined (as something other than a package) in file"
                  + " \"conflict.proto\".");
      assertThat(builder.findSymbol("Conflict")).isSameInstanceAs(conflictMsg);
    }

    @Test
    public void testInvalidSymbolIdentifierRejected() {
      FileDescriptorProto digitStartProto =
          FileDescriptorProto.newBuilder()
              .setName("digit_start.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("1Bad"))
              .build();
      DescriptorValidationException digitStartException =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(digitStartProto, new FileDescriptor[0]));
      assertThat(digitStartException)
          .hasMessageThat()
          .contains("\"1Bad\" is not a valid identifier.");

      FileDescriptorProto badCharProto =
          FileDescriptorProto.newBuilder()
              .setName("bad_char.proto")
              .addMessageType(DescriptorProto.newBuilder().setName("bad-name"))
              .build();
      DescriptorValidationException badCharException =
          assertThrows(
              DescriptorValidationException.class,
              () -> FileDescriptor.buildFrom(badCharProto, new FileDescriptor[0]));
      assertThat(badCharException)
          .hasMessageThat()
          .contains("\"bad-name\" is not a valid identifier.");
    }

    @Test
    public void testConcurrentLookupsOnFrozenTable() throws Exception {
      FileDescriptorProto.Builder fileProto =
          FileDescriptorProto.newBuilder().setName("concurrent.proto").setPackage("conc");
      for (int i = 0; i < 100; i++) {
        fileProto.addMessageType(DescriptorProto.newBuilder().setName("Message" + i));
      }
      FileDescriptor file = FileDescriptor.buildFrom(fileProto.build(), new FileDescriptor[0]);

      int threadCount = 16;
      ExecutorService executor = Executors.newFixedThreadPool(threadCount);
      CountDownLatch start = new CountDownLatch(1);
      List<Future<Void>> futures = new ArrayList<>(threadCount);
      try {
        for (int t = 0; t < threadCount; t++) {
          futures.add(
              executor.submit(() -> {
                start.await();
                for (int i = 0; i < 100; i++) {
                  Descriptor d = file.findMessageTypeByName("Message" + i);
                  assertWithMessage("Message%s", i).that(d).isNotNull();
                  assertThat(d.getName()).isEqualTo("Message" + i);
                }
                assertThat(file.findMessageTypeByName("Missing")).isNull();
                return null;
              }));
        }
        start.countDown();
        for (Future<Void> future : futures) {
          future.get();
        }
      } finally {
        executor.shutdown();
      }
    }

    @Test
    public void testExactMaxLinearProbes32_staysInOpenAddressedArray() throws Exception {
      List<String> collidingNames = buildCollidingNames(6);
      assertSingleClusterLayout("probe_32", "Msg", collidingNames.get(0), 128);
      FileDescriptorProto fileProto =
          buildCollidingFieldsFileProto(
              "probe_32.proto", "probe_32", "Msg", collidingNames.subList(0, 32));

      FileDescriptor file = FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);
      Descriptor descriptor = file.findMessageTypeByName("Msg");

      assertThat(file.tables.isUsingFallbackMap()).isFalse();
      assertThat(descriptor).isNotNull();
      for (int i = 0; i < 32; i++) {
        FieldDescriptor field = descriptor.findFieldByName(collidingNames.get(i));
        assertWithMessage("colliding hit %s", i).that(field).isNotNull();
        assertWithMessage("colliding field number %s", i).that(field.getNumber()).isEqualTo(i + 1);
      }
      for (int i = 32; i < collidingNames.size(); i++) {
        assertWithMessage("colliding miss %s", i)
            .that(descriptor.findFieldByName(collidingNames.get(i)))
            .isNull();
      }
      assertThat(file.tables.isUsingFallbackMap()).isFalse();
    }

    @Test
    public void testExceedingMaxLinearProbes33_triggersFallbackMap() throws Exception {
      List<String> collidingNames = buildCollidingNames(6);
      assertSingleClusterLayout("probe_32", "Msg", collidingNames.get(0), 128);
      FileDescriptorProto fileProto =
          buildCollidingFieldsFileProto(
              "probe_33.proto", "probe_32", "Msg", collidingNames.subList(0, 33));

      FileDescriptor file = FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);
      Descriptor descriptor = file.findMessageTypeByName("Msg");

      assertThat(file.tables.isUsingFallbackMap()).isTrue();
      assertThat(descriptor).isNotNull();
      for (int i = 0; i < 33; i++) {
        FieldDescriptor field = descriptor.findFieldByName(collidingNames.get(i));
        assertWithMessage("colliding hit %s", i).that(field).isNotNull();
        assertWithMessage("colliding field number %s", i).that(field.getNumber()).isEqualTo(i + 1);
      }
      for (int i = 33; i < collidingNames.size(); i++) {
        assertWithMessage("colliding miss %s", i)
            .that(descriptor.findFieldByName(collidingNames.get(i)))
            .isNull();
      }
    }

    @Test
    public void testConcatenatedAdjacentMaxClusters_stayOffFallbackAndBoundMissProbing()
        throws Exception {
      // Prefixes "c424_" (home slot 26 -> [26, 57]) and "c56_" (home slot 58 -> [58, 89]) form two
      // adjacent 32-element clusters in a 256-slot table (66 symbols total) with no empty slot
      // between them, while "adj" (slot 24) and "adj.Msg" (slot 251) stay disjoint.
      List<String> cluster1 = buildCollidingNames("c424_", 6);
      List<String> cluster2 = buildCollidingNames("c56_", 6);
      assertAdjacentClustersLayout("adj", "Msg", cluster1.get(0), cluster2.get(0), 256);

      List<String> allFields = new ArrayList<>(64);
      allFields.addAll(cluster1.subList(0, 32));
      allFields.addAll(cluster2.subList(0, 32));
      FileDescriptorProto fileProto =
          buildCollidingFieldsFileProto("adjacent_clusters.proto", "adj", "Msg", allFields);

      FileDescriptor file = FileDescriptor.buildFrom(fileProto, new FileDescriptor[0]);
      Descriptor descriptor = file.findMessageTypeByName("Msg");

      assertThat(file.tables.isUsingFallbackMap()).isFalse();
      assertThat(descriptor).isNotNull();
      for (int i = 0; i < 32; i++) {
        FieldDescriptor firstClusterField = descriptor.findFieldByName(cluster1.get(i));
        assertWithMessage("cluster1 hit %s", i).that(firstClusterField).isNotNull();
        assertWithMessage("cluster1 field number %s", i)
            .that(firstClusterField.getNumber())
            .isEqualTo(i + 1);

        FieldDescriptor secondClusterField = descriptor.findFieldByName(cluster2.get(i));
        assertWithMessage("cluster2 hit %s", i).that(secondClusterField).isNotNull();
        assertWithMessage("cluster2 field number %s", i)
            .that(secondClusterField.getNumber())
            .isEqualTo(33 + i);
      }
      for (int i = 32; i < 64; i++) {
        assertWithMessage("cluster1 colliding miss %s", i)
            .that(descriptor.findFieldByName(cluster1.get(i)))
            .isNull();
        assertWithMessage("cluster2 colliding miss %s", i)
            .that(descriptor.findFieldByName(cluster2.get(i)))
            .isNull();
      }
      assertThat(
              file.tables.findSymbol(
                  "adj.Msg." + cluster1.get(0), FileDescriptorTables.SearchFilter.TYPES_ONLY))
          .isNull();
      assertThat(
              file.tables.findSymbol(
                  "adj.Msg." + cluster2.get(31), FileDescriptorTables.SearchFilter.ALL_SYMBOLS))
          .isSameInstanceAs(descriptor.findFieldByName(cluster2.get(31)));
      assertThat(file.tables.isUsingFallbackMap()).isFalse();
    }

    private static List<String> buildCollidingNames(int pairCount) {
      return buildCollidingNames("", pairCount);
    }

    private static List<String> buildCollidingNames(String prefix, int pairCount) {
      int count = 1 << pairCount;
      List<String> names = new ArrayList<>(count);
      int expectedHash = 0;
      for (int mask = 0; mask < count; mask++) {
        StringBuilder name = new StringBuilder(prefix.length() + pairCount * 2);
        name.append(prefix);
        for (int bit = 0; bit < pairCount; bit++) {
          name.append(((mask >>> bit) & 1) == 0 ? "Aa" : "BB");
        }
        String candidate = name.toString();
        if (mask == 0) {
          expectedHash = candidate.hashCode();
        } else if (candidate.hashCode() != expectedHash) {
          throw new IllegalStateException("Expected colliding hash for " + candidate);
        }
        names.add(candidate);
      }
      return names;
    }

    private static FileDescriptorProto buildCollidingFieldsFileProto(
        String fileName, String packageName, String messageName, List<String> fieldNames) {
      DescriptorProto.Builder message = DescriptorProto.newBuilder().setName(messageName);
      for (int i = 0; i < fieldNames.size(); i++) {
        message.addField(
            FieldDescriptorProto.newBuilder()
                .setName(fieldNames.get(i))
                .setNumber(i + 1)
                .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                .setType(FieldDescriptorProto.Type.TYPE_INT32));
      }
      return FileDescriptorProto.newBuilder()
          .setName(fileName)
          .setPackage(packageName)
          .addMessageType(message)
          .build();
    }

    private static void assertSingleClusterLayout(
        String packageName, String messageName, String sampleField, int tableSize) {
      int mask = tableSize - 1;
      int pkgSlot = FileDescriptorTables.smear(packageName.hashCode()) & mask;
      int msgSlot = FileDescriptorTables.smear((packageName + "." + messageName).hashCode()) & mask;
      int fieldSlot =
          FileDescriptorTables.smear(
                  (packageName + "." + messageName + "." + sampleField).hashCode())
              & mask;
      for (int offset = 0; offset < 32; offset++) {
        int slot = (fieldSlot + offset) & mask;
        if (slot == pkgSlot || slot == msgSlot) {
          throw new IllegalStateException(
              "Metadata symbol unexpectedly overlaps cluster slot " + slot);
        }
      }
    }

    private static void assertAdjacentClustersLayout(
        String packageName,
        String messageName,
        String firstClusterSample,
        String secondClusterSample,
        int tableSize) {
      int mask = tableSize - 1;
      int pkgSlot = FileDescriptorTables.smear(packageName.hashCode()) & mask;
      int msgSlot = FileDescriptorTables.smear((packageName + "." + messageName).hashCode()) & mask;
      int cluster1Slot =
          FileDescriptorTables.smear(
                  (packageName + "." + messageName + "." + firstClusterSample).hashCode())
              & mask;
      int cluster2Slot =
          FileDescriptorTables.smear(
                  (packageName + "." + messageName + "." + secondClusterSample).hashCode())
              & mask;
      if (((cluster1Slot + 32) & mask) != cluster2Slot) {
        throw new IllegalStateException(
            "Expected adjacent cluster slots, got " + cluster1Slot + " and " + cluster2Slot);
      }
      for (int offset = -1; offset <= 64; offset++) {
        int slot = (cluster1Slot + offset) & mask;
        if (slot == pkgSlot || slot == msgSlot) {
          throw new IllegalStateException(
              "Metadata symbol unexpectedly overlaps or borders adjacent clusters at slot " + slot);
        }
      }
    }
  }
}
