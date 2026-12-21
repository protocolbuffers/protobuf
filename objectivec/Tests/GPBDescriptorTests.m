// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <locale.h>
#import <objc/runtime.h>

#import "GPBDescriptor.h"
#import "GPBDescriptor_PackagePrivate.h"
#import "GPBTestUtilities.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestObjc.pbobjc.h"
#import "objectivec/Tests/UnittestObjcOptions.pbobjc.h"

@interface DescriptorTests : GPBTestCase
@end

@implementation DescriptorTests

- (void)testDescriptor_file {
  // unittest.proto specifies `option objc_class_prefix = ""`.
  GPBDescriptor *testAllTypesDesc = [TestAllTypes descriptor];
  GPBFileDescriptor *file1 = testAllTypesDesc.file;
  XCTAssertNotNil(file1);
  XCTAssertEqualObjects(file1.package, @"objc.protobuf.tests");
  XCTAssertEqualObjects(file1.objcPrefix, @"");
  XCTAssertEqual(testAllTypesDesc.file, file1);  // Ptr comparison

  GPBDescriptor *prefixedDesc = [GPBTESTPrefixedParentMessage descriptor];
  GPBFileDescriptor *prefixedFile = prefixedDesc.file;
  XCTAssertNotNil(prefixedFile);
  XCTAssertEqualObjects(prefixedFile.package, @"objc.protobuf.tests.options");
  XCTAssertEqualObjects(prefixedFile.objcPrefix, @"GPBTEST");
  XCTAssertEqual(prefixedDesc.file, prefixedFile);  // Ptr comparison
}

- (void)testDescriptor_containingType {
  GPBDescriptor *testAllTypesDesc = [TestAllTypes descriptor];
  GPBDescriptor *nestedMessageDesc = [TestAllTypes_NestedMessage descriptor];
  XCTAssertNil(testAllTypesDesc.containingType);
  XCTAssertNotNil(nestedMessageDesc.containingType);
  XCTAssertEqual(nestedMessageDesc.containingType, testAllTypesDesc);  // Ptr comparison
}

- (void)testDescriptor_fullName {
  GPBDescriptor *testAllTypesDesc = [TestAllTypes descriptor];
  XCTAssertEqualObjects(testAllTypesDesc.fullName, @"objc.protobuf.tests.TestAllTypes");
  GPBDescriptor *nestedMessageDesc = [TestAllTypes_NestedMessage descriptor];
  XCTAssertEqualObjects(nestedMessageDesc.fullName,
                        @"objc.protobuf.tests.TestAllTypes.NestedMessage");

  // Prefixes removed.
  GPBDescriptor *descDesc = [GPBTESTPrefixedParentMessage descriptor];
  XCTAssertEqualObjects(descDesc.fullName, @"objc.protobuf.tests.options.PrefixedParentMessage");
  GPBDescriptor *descExtRngDesc = [GPBTESTPrefixedParentMessage_Child descriptor];
  XCTAssertEqualObjects(descExtRngDesc.fullName,
                        @"objc.protobuf.tests.options.PrefixedParentMessage.Child");

  // Things that get "_Class" added.
  GPBDescriptor *pointDesc = [Point_Class descriptor];
  XCTAssertEqualObjects(pointDesc.fullName, @"objc.protobuf.tests.Point");
  GPBDescriptor *pointRectDesc = [Point_Rect descriptor];
  XCTAssertEqualObjects(pointRectDesc.fullName, @"objc.protobuf.tests.Point.Rect");
}

- (void)testFieldDescriptor {
  GPBDescriptor *descriptor = [TestAllTypes descriptor];

  // Nested Enum
  GPBFieldDescriptor *fieldDescriptorWithName = [descriptor fieldWithName:@"optionalNestedEnum"];
  XCTAssertNotNil(fieldDescriptorWithName);
  GPBFieldDescriptor *fieldDescriptorWithNumber = [descriptor fieldWithNumber:21];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNotNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqualObjects(fieldDescriptorWithNumber.enumDescriptor.name, @"TestAllTypes_NestedEnum");
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeEnum);

  // Foreign Enum
  fieldDescriptorWithName = [descriptor fieldWithName:@"optionalForeignEnum"];
  XCTAssertNotNil(fieldDescriptorWithName);
  fieldDescriptorWithNumber = [descriptor fieldWithNumber:22];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNotNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqualObjects(fieldDescriptorWithNumber.enumDescriptor.name, @"ForeignEnum");
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeEnum);

  // Import Enum
  fieldDescriptorWithName = [descriptor fieldWithName:@"optionalImportEnum"];
  XCTAssertNotNil(fieldDescriptorWithName);
  fieldDescriptorWithNumber = [descriptor fieldWithNumber:23];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNotNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqualObjects(fieldDescriptorWithNumber.enumDescriptor.name, @"ImportEnum");
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeEnum);

  // Nested Message
  fieldDescriptorWithName = [descriptor fieldWithName:@"optionalNestedMessage"];
  XCTAssertNotNil(fieldDescriptorWithName);
  fieldDescriptorWithNumber = [descriptor fieldWithNumber:18];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeMessage);

  // Foreign Message
  fieldDescriptorWithName = [descriptor fieldWithName:@"optionalForeignMessage"];
  XCTAssertNotNil(fieldDescriptorWithName);
  fieldDescriptorWithNumber = [descriptor fieldWithNumber:19];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeMessage);

  // Import Message
  fieldDescriptorWithName = [descriptor fieldWithName:@"optionalImportMessage"];
  XCTAssertNotNil(fieldDescriptorWithName);
  fieldDescriptorWithNumber = [descriptor fieldWithNumber:20];
  XCTAssertNotNil(fieldDescriptorWithNumber);
  XCTAssertEqual(fieldDescriptorWithName, fieldDescriptorWithNumber);
  XCTAssertNil(fieldDescriptorWithNumber.enumDescriptor);
  XCTAssertEqual(fieldDescriptorWithName.number, fieldDescriptorWithNumber.number);
  XCTAssertEqual(fieldDescriptorWithName.dataType, GPBDataTypeMessage);

  // Some failed lookups.
  XCTAssertNil([descriptor fieldWithName:@"NOT THERE"]);
  XCTAssertNil([descriptor fieldWithNumber:9876543]);
}

- (void)testFieldDescriptorMapKeyDataType {
  GPBDescriptor *descriptor = [TestMap descriptor];
  struct {
    uint32_t fieldNumber;
    GPBDataType expectedKeyType;
  } const kCases[] = {
      {TestMap_FieldNumber_MapInt32Int32, GPBDataTypeInt32},
      {TestMap_FieldNumber_MapInt64Int64, GPBDataTypeInt64},
      {TestMap_FieldNumber_MapUint32Uint32, GPBDataTypeUInt32},
      {TestMap_FieldNumber_MapUint64Uint64, GPBDataTypeUInt64},
      {TestMap_FieldNumber_MapSint32Sint32, GPBDataTypeSInt32},
      {TestMap_FieldNumber_MapSint64Sint64, GPBDataTypeSInt64},
      {TestMap_FieldNumber_MapFixed32Fixed32, GPBDataTypeFixed32},
      {TestMap_FieldNumber_MapFixed64Fixed64, GPBDataTypeFixed64},
      {TestMap_FieldNumber_MapSfixed32Sfixed32, GPBDataTypeSFixed32},
      {TestMap_FieldNumber_MapSfixed64Sfixed64, GPBDataTypeSFixed64},
      {TestMap_FieldNumber_MapBoolBool, GPBDataTypeBool},
      {TestMap_FieldNumber_MapStringString, GPBDataTypeString},
  };
  for (size_t i = 0; i < GPBARRAYSIZE(kCases); ++i) {
    GPBFieldDescriptor *field = [descriptor fieldWithNumber:kCases[i].fieldNumber];
    XCTAssertNotNil(field);
    XCTAssertEqual(field.fieldType, GPBFieldTypeMap);
    XCTAssertEqual(field.mapKeyDataType, kCases[i].expectedKeyType);
  }
}

- (void)testEnumDescriptor {
  GPBEnumDescriptor *descriptor = TestAllTypes_NestedEnum_EnumDescriptor();

  NSString *enumName = [descriptor enumNameForValue:1];
  XCTAssertNotNil(enumName);
  int32_t value;
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestAllTypes_NestedEnum_Foo"]);
  XCTAssertTrue([descriptor getValue:NULL forEnumName:@"TestAllTypes_NestedEnum_Foo"]);
  XCTAssertEqual(value, TestAllTypes_NestedEnum_Foo);

  enumName = [descriptor enumNameForValue:2];
  XCTAssertNotNil(enumName);
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestAllTypes_NestedEnum_Bar"]);
  XCTAssertEqual(value, TestAllTypes_NestedEnum_Bar);

  enumName = [descriptor enumNameForValue:3];
  XCTAssertNotNil(enumName);
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestAllTypes_NestedEnum_Baz"]);
  XCTAssertEqual(value, TestAllTypes_NestedEnum_Baz);

  // TextFormat
  enumName = [descriptor textFormatNameForValue:1];
  XCTAssertNotNil(enumName);
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:@"FOO"]);
  XCTAssertEqual(value, TestAllTypes_NestedEnum_Foo);
  XCTAssertNil([descriptor textFormatNameForValue:99999]);

  // Bad values
  enumName = [descriptor enumNameForValue:0];
  XCTAssertNil(enumName);
  XCTAssertFalse([descriptor getValue:&value forEnumName:@"Unknown"]);
  XCTAssertFalse([descriptor getValue:NULL forEnumName:@"Unknown"]);
  XCTAssertFalse([descriptor getValue:&value forEnumName:@"TestAllTypes_NestedEnum_Unknown"]);
  XCTAssertFalse([descriptor getValue:NULL forEnumName:@"TestAllTypes_NestedEnum_Unknown"]);
  XCTAssertFalse([descriptor getValue:NULL forEnumTextFormatName:@"Unknown"]);
  XCTAssertFalse([descriptor getValue:&value forEnumTextFormatName:@"Unknown"]);
}

- (void)testEnumDescriptorIntrospection {
  GPBEnumDescriptor *descriptor = TestAllTypes_NestedEnum_EnumDescriptor();

  XCTAssertEqual(descriptor.enumNameCount, 4U);
  XCTAssertEqualObjects([descriptor getEnumNameForIndex:0], @"TestAllTypes_NestedEnum_Foo");
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:0], @"FOO");
  XCTAssertEqualObjects([descriptor getEnumNameForIndex:1], @"TestAllTypes_NestedEnum_Bar");
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:1], @"BAR");
  XCTAssertEqualObjects([descriptor getEnumNameForIndex:2], @"TestAllTypes_NestedEnum_Baz");
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:2], @"BAZ");
  XCTAssertEqualObjects([descriptor getEnumNameForIndex:3], @"TestAllTypes_NestedEnum_Neg");
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:3], @"NEG");
}

- (void)testEnumDescriptorIntrospectionWithAlias {
  GPBEnumDescriptor *descriptor = TestEnumWithDupValue_EnumDescriptor();
  NSString *enumName;
  int32_t value;

  XCTAssertEqual(descriptor.enumNameCount, 5U);

  enumName = [descriptor getEnumNameForIndex:0];
  XCTAssertEqualObjects(enumName, @"TestEnumWithDupValue_Foo1");
  XCTAssertTrue([descriptor getValue:&value forEnumName:enumName]);
  XCTAssertEqual(value, 1);
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:0], @"FOO1");

  enumName = [descriptor getEnumNameForIndex:1];
  XCTAssertEqualObjects(enumName, @"TestEnumWithDupValue_Bar1");
  XCTAssertTrue([descriptor getValue:&value forEnumName:enumName]);
  XCTAssertEqual(value, 2);
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:1], @"BAR1");

  enumName = [descriptor getEnumNameForIndex:2];
  XCTAssertEqualObjects(enumName, @"TestEnumWithDupValue_Baz");
  XCTAssertTrue([descriptor getValue:&value forEnumName:enumName]);
  XCTAssertEqual(value, 3);
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:2], @"BAZ");

  enumName = [descriptor getEnumNameForIndex:3];
  XCTAssertEqualObjects(enumName, @"TestEnumWithDupValue_Foo2");
  XCTAssertTrue([descriptor getValue:&value forEnumName:enumName]);
  XCTAssertEqual(value, 1);
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:3], @"FOO2");

  enumName = [descriptor getEnumNameForIndex:4];
  XCTAssertEqualObjects(enumName, @"TestEnumWithDupValue_Bar2");
  XCTAssertTrue([descriptor getValue:&value forEnumName:enumName]);
  XCTAssertEqual(value, 2);
  XCTAssertEqualObjects([descriptor getEnumTextFormatNameForIndex:4], @"BAR2");
}

- (void)testEnumAliasNameCollisions {
  GPBEnumDescriptor *descriptor = TestEnumObjCNameCollision_EnumDescriptor();
  NSString *textFormatName;
  int32_t value;

  XCTAssertEqual(descriptor.enumNameCount, 11U);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:0], @"TestEnumObjCNameCollision_Foo");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:0];
  XCTAssertEqualObjects(textFormatName, @"FOO");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 1);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:1], @"TestEnumObjCNameCollision_Foo");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:1];
  XCTAssertEqualObjects(textFormatName, @"foo");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 1);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:2], @"TestEnumObjCNameCollision_Bar");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:2];
  XCTAssertEqualObjects(textFormatName, @"BAR");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 2);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:3], @"TestEnumObjCNameCollision_Mumble");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:3];
  XCTAssertEqualObjects(textFormatName, @"mumble");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 2);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:4], @"TestEnumObjCNameCollision_Mumble");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:4];
  XCTAssertEqualObjects(textFormatName, @"MUMBLE");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 2);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:5], @"TestEnumObjCNameCollision_FooBar");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:5];
  XCTAssertEqualObjects(textFormatName, @"FOO_BAR");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 3);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:6], @"TestEnumObjCNameCollision_Canon");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:6];
  XCTAssertEqualObjects(textFormatName, @"CANON");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 4);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:7], @"TestEnumObjCNameCollision_Canon");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:7];
  XCTAssertEqualObjects(textFormatName, @"FooBar");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 4);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:8], @"TestEnumObjCNameCollision_EarlyBase");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:8];
  XCTAssertEqualObjects(textFormatName, @"EARLY_BASE");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 5);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:9], @"TestEnumObjCNameCollision_EarlyBase");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:9];
  XCTAssertEqualObjects(textFormatName, @"BAZ_QUX");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 5);

  XCTAssertEqualObjects([descriptor getEnumNameForIndex:10], @"TestEnumObjCNameCollision_BazQux");
  textFormatName = [descriptor getEnumTextFormatNameForIndex:10];
  XCTAssertEqualObjects(textFormatName, @"BazQux");
  XCTAssertTrue([descriptor getValue:&value forEnumTextFormatName:textFormatName]);
  XCTAssertEqual(value, 6);
  XCTAssertEqual(TestEnumObjCNameCollision_BazQux, 6);

  // Objective-C enum name reflection must map every emitted enumerator name to
  // its own numeric value, even when an earlier alias collided with it.
  XCTAssertEqualObjects([descriptor enumNameForValue:3], @"TestEnumObjCNameCollision_FooBar");
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestEnumObjCNameCollision_FooBar"]);
  XCTAssertEqual(value, 3);
  XCTAssertEqualObjects([descriptor enumNameForValue:4], @"TestEnumObjCNameCollision_Canon");
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestEnumObjCNameCollision_Canon"]);
  XCTAssertEqual(value, 4);
  XCTAssertEqualObjects([descriptor enumNameForValue:5], @"TestEnumObjCNameCollision_EarlyBase");
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestEnumObjCNameCollision_EarlyBase"]);
  XCTAssertEqual(value, 5);
  XCTAssertEqualObjects([descriptor enumNameForValue:6], @"TestEnumObjCNameCollision_BazQux");
  XCTAssertTrue([descriptor getValue:&value forEnumName:@"TestEnumObjCNameCollision_BazQux"]);
  XCTAssertEqual(value, 6);

  // Field and extension defaults targeting cross-number colliding aliases must
  // resolve to the alias's numeric value, not the colliding enumerator.
  TestEnumObjCNameCollisionMessage *msg = [TestEnumObjCNameCollisionMessage message];
  XCTAssertEqual(msg.defaultAlias, TestEnumObjCNameCollision_Canon);
  XCTAssertEqual(msg.defaultAlias, 4);
  XCTAssertEqual(msg.defaultEarlyAlias, TestEnumObjCNameCollision_EarlyBase);
  XCTAssertEqual(msg.defaultEarlyAlias, 5);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *ext = Objc_Protobuf_Tests_extension_ExtDefaultAlias();
  GPBExtensionDescriptor *earlyExt = Objc_Protobuf_Tests_extension_ExtDefaultEarlyAlias();
#else
  GPBExtensionDescriptor *ext = [UnittestObjcRoot extDefaultAlias];
  GPBExtensionDescriptor *earlyExt = [UnittestObjcRoot extDefaultEarlyAlias];
#endif
  XCTAssertEqualObjects(ext.defaultValue, @(TestEnumObjCNameCollision_Canon));
  XCTAssertEqualObjects(earlyExt.defaultValue, @(TestEnumObjCNameCollision_EarlyBase));
}

- (void)testEnumValueValidator {
  GPBDescriptor *descriptor = [TestAllTypes descriptor];
  GPBFieldDescriptor *fieldDescriptor = [descriptor fieldWithName:@"optionalNestedEnum"];

  // Valid values
  XCTAssertTrue([fieldDescriptor isValidEnumValue:1]);
  XCTAssertTrue([fieldDescriptor isValidEnumValue:2]);
  XCTAssertTrue([fieldDescriptor isValidEnumValue:3]);
  XCTAssertTrue([fieldDescriptor isValidEnumValue:-1]);

  // Invalid values
  XCTAssertFalse([fieldDescriptor isValidEnumValue:4]);
  XCTAssertFalse([fieldDescriptor isValidEnumValue:0]);
  XCTAssertFalse([fieldDescriptor isValidEnumValue:-2]);
}

- (void)testOneofDescriptor {
  GPBDescriptor *descriptor = [TestOneof2 descriptor];

  GPBFieldDescriptor *fooStringField =
      [descriptor fieldWithNumber:TestOneof2_FieldNumber_FooString];
  XCTAssertNotNil(fooStringField);
  GPBFieldDescriptor *barStringField =
      [descriptor fieldWithNumber:TestOneof2_FieldNumber_BarString];
  XCTAssertNotNil(barStringField);

  // Check the oneofs to have what is expected but not other onesofs

  GPBOneofDescriptor *oneofFoo = [descriptor oneofWithName:@"foo"];
  XCTAssertNotNil(oneofFoo);
  XCTAssertNotNil([oneofFoo fieldWithName:@"fooString"]);
  XCTAssertNil([oneofFoo fieldWithName:@"barString"]);

  GPBOneofDescriptor *oneofBar = [descriptor oneofWithName:@"bar"];
  XCTAssertNotNil(oneofBar);
  XCTAssertNil([oneofBar fieldWithName:@"fooString"]);
  XCTAssertNotNil([oneofBar fieldWithName:@"barString"]);

  // Pointer comparisons against lookups from message.

  XCTAssertEqual([oneofFoo fieldWithNumber:TestOneof2_FieldNumber_FooString], fooStringField);
  XCTAssertEqual([oneofFoo fieldWithName:@"fooString"], fooStringField);

  XCTAssertEqual([oneofBar fieldWithNumber:TestOneof2_FieldNumber_BarString], barStringField);
  XCTAssertEqual([oneofBar fieldWithName:@"barString"], barStringField);

  // Unknown oneof not found.

  XCTAssertNil([descriptor oneofWithName:@"mumble"]);
  XCTAssertNil([descriptor oneofWithName:@"Foo"]);

  // Unknown oneof item.

  XCTAssertNil([oneofFoo fieldWithName:@"mumble"]);
  XCTAssertNil([oneofFoo fieldWithNumber:666]);

  // Field exists, but not in this oneof.

  XCTAssertNil([oneofFoo fieldWithName:@"barString"]);
  XCTAssertNil([oneofFoo fieldWithNumber:TestOneof2_FieldNumber_BarString]);
  XCTAssertNil([oneofBar fieldWithName:@"fooString"]);
  XCTAssertNil([oneofBar fieldWithNumber:TestOneof2_FieldNumber_FooString]);

  // Check pointers back to the enclosing oneofs.
  // (pointer comparisons)
  XCTAssertEqual(fooStringField.containingOneof, oneofFoo);
  XCTAssertEqual(barStringField.containingOneof, oneofBar);
  GPBFieldDescriptor *bazString = [descriptor fieldWithNumber:TestOneof2_FieldNumber_BazString];
  XCTAssertNotNil(bazString);
  XCTAssertNil(bazString.containingOneof);
}

- (void)testExtensiondDescriptor {
  Class msgClass = [TestAllExtensions class];
  Class packedMsgClass = [TestPackedExtensions class];

  // Int

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *descriptor = Objc_Protobuf_Tests_extension_OptionalInt32Extension();
#else
  GPBExtensionDescriptor *descriptor = [UnittestRoot optionalInt32Extension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertEqualObjects(descriptor.defaultValue, @0);
  XCTAssertNil(descriptor.enumDescriptor);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_DefaultInt32Extension();
#else
  descriptor = [UnittestRoot defaultInt32Extension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertEqualObjects(descriptor.defaultValue, @41);
  XCTAssertNil(descriptor.enumDescriptor);

  // Enum

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension();
#else
  descriptor = [UnittestRoot optionalNestedEnumExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertEqualObjects(descriptor.defaultValue, @1);
  XCTAssertEqualObjects(descriptor.enumDescriptor.name, @"TestAllTypes_NestedEnum");

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_DefaultNestedEnumExtension();
#else
  descriptor = [UnittestRoot defaultNestedEnumExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertEqualObjects(descriptor.defaultValue, @2);
  XCTAssertEqualObjects(descriptor.enumDescriptor.name, @"TestAllTypes_NestedEnum");

  // Message

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension();
#else
  descriptor = [UnittestRoot optionalNestedMessageExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertNil(descriptor.enumDescriptor);

  // Repeated Int

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_RepeatedInt32Extension();
#else
  descriptor = [UnittestRoot repeatedInt32Extension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertNil(descriptor.enumDescriptor);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_PackedInt32Extension();
#else
  descriptor = [UnittestRoot packedInt32Extension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, packedMsgClass);  // ptr equality
  XCTAssertTrue(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertNil(descriptor.enumDescriptor);

  // Repeated Enum

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension();
#else
  descriptor = [UnittestRoot repeatedNestedEnumExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertEqualObjects(descriptor.enumDescriptor.name, @"TestAllTypes_NestedEnum");

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_PackedEnumExtension();
#else
  descriptor = [UnittestRoot packedEnumExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, packedMsgClass);  // ptr equality
  XCTAssertTrue(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertEqualObjects(descriptor.enumDescriptor.name, @"ForeignEnum");

  // Repeated Message

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  descriptor = Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension();
#else
  descriptor = [UnittestRoot repeatedNestedMessageExtension];
#endif
  XCTAssertNotNil(descriptor);
  XCTAssertEqual(descriptor.containingMessageClass, msgClass);  // ptr equality
  XCTAssertFalse(descriptor.isPackable);
  XCTAssertNil(descriptor.defaultValue);
  XCTAssertNil(descriptor.enumDescriptor);

  // Compare (used internally for serialization).

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *ext1 = Objc_Protobuf_Tests_extension_OptionalInt32Extension();
#else
  GPBExtensionDescriptor *ext1 = [UnittestRoot optionalInt32Extension];
#endif
  XCTAssertEqual(ext1.fieldNumber, 1u);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *ext2 = Objc_Protobuf_Tests_extension_OptionalInt64Extension();
#else
  GPBExtensionDescriptor *ext2 = [UnittestRoot optionalInt64Extension];
#endif
  XCTAssertEqual(ext2.fieldNumber, 2u);

  XCTAssertEqual([ext1 compareByFieldNumber:ext2], NSOrderedAscending);
  XCTAssertEqual([ext2 compareByFieldNumber:ext1], NSOrderedDescending);
  XCTAssertEqual([ext1 compareByFieldNumber:ext1], NSOrderedSame);
}

- (void)testEnumTextFormatNameFallbackLocaleIndependentASCII {
  // Foo_EnumDescriptor() uses the fallback camelCase -> UPPER_SNAKE_CASE path
  // (extraTextFormatInfo_ == NULL) and contains lowercase 'i' in SerializedSize and Size.
  GPBEnumDescriptor *descriptor = Foo_EnumDescriptor();
  XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_SerializedSize], @"SERIALIZED_SIZE");
  XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_Size], @"SIZE");
  XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_Other], @"OTHER");

  char *savedLocale = setlocale(LC_CTYPE, NULL);
  NSString *savedLocaleCopy = savedLocale ? [NSString stringWithUTF8String:savedLocale] : nil;
  @try {
    if (setlocale(LC_CTYPE, "tr_TR.ISO8859-9") == NULL &&
        setlocale(LC_CTYPE, "tr_TR.UTF-8") == NULL) {
      XCTSkip(@"Turkish LC_CTYPE locale is unavailable on this runner.");
    }
    XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_SerializedSize],
                          @"SERIALIZED_SIZE");
    XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_Size], @"SIZE");
    XCTAssertEqualObjects([descriptor textFormatNameForValue:Foo_Other], @"OTHER");
  } @finally {
    if (savedLocaleCopy) {
      setlocale(LC_CTYPE, [savedLocaleCopy UTF8String]);
    }
  }
}

@end
