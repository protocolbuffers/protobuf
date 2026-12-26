// Protocol Buffers - Google's data interchange format
// Copyright 2015 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <math.h>

#import "GPBMessage.h"
#import "GPBTestUtilities.h"
#import "GPBUtilities.h"
#import "objectivec/Tests/MapProto2Unittest.pbobjc.h"
#import "objectivec/Tests/MapUnittest.pbobjc.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestMapAllTypes.pbobjc.h"
#import "objectivec/Tests/UnittestPreserveUnknownEnum.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto2.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto3.pbobjc.h"

@interface MessageSerializationTests : GPBTestCase
@end

@implementation MessageSerializationTests

// TODO: Pull tests over from GPBMessageTests that are serialization
// specific.

- (void)testProto3SerializationHandlingDefaults {
  // Proto2 covered in other tests.

  Message3 *msg = [[Message3 alloc] init];

  // Add defaults, no output.

  NSData *data = [msg data];
  XCTAssertEqual([data length], 0U);

  // All zeros, still nothing.

  msg.optionalInt32 = 0;
  msg.optionalInt64 = 0;
  msg.optionalUint32 = 0;
  msg.optionalUint64 = 0;
  msg.optionalSint32 = 0;
  msg.optionalSint64 = 0;
  msg.optionalFixed32 = 0;
  msg.optionalFixed64 = 0;
  msg.optionalSfixed32 = 0;
  msg.optionalSfixed64 = 0;
  msg.optionalFloat = 0.0f;
  msg.optionalDouble = 0.0;
  msg.optionalBool = NO;
  msg.optionalString = @"";
  msg.optionalBytes = [NSData data];
  msg.optionalEnum = Message3_Enum_Foo;  // first value

  data = [msg data];
  XCTAssertEqual([data length], 0U);

  // The two that also take nil as nothing.

  msg.optionalString = nil;
  msg.optionalBytes = nil;

  data = [msg data];
  XCTAssertEqual([data length], 0U);

  // Set one field...

  msg.optionalInt32 = 1;

  data = [msg data];
  const uint8_t expectedBytes[] = {0x08, 0x01};
  NSData *expected = [NSData dataWithBytes:expectedBytes length:2];
  XCTAssertEqualObjects(data, expected);

  // Back to zero...

  msg.optionalInt32 = 0;

  data = [msg data];
  XCTAssertEqual([data length], 0U);

  [msg release];
}

- (void)testProto3SerializationNegativeZero {
  Message3 *msg = [[Message3 alloc] init];

  // Implicit-presence (proto3) float/double fields must preserve -0.0.
  msg.optionalFloat = -0.0f;
  msg.optionalDouble = -0.0;
  XCTAssertEqual(msg.optionalFloat, 0.0f);
  XCTAssertNotEqual(signbit(msg.optionalFloat), 0);
  XCTAssertEqual(msg.optionalDouble, 0.0);
  XCTAssertNotEqual(signbit(msg.optionalDouble), 0);

  NSData *data = [msg data];
  // Field 11 (float, tag 0x5d) = -0.0f (0x80000000 LE),
  // Field 12 (double, tag 0x61) = -0.0 (0x8000000000000000 LE).
  const uint8_t expectedBytes[] = {
      0x5d, 0x00, 0x00, 0x00, 0x80, 0x61, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
  };
  NSData *expected = [NSData dataWithBytes:expectedBytes length:sizeof(expectedBytes)];
  XCTAssertEqualObjects(data, expected);

  // Round-trip via wire parse preserves -0.0, equality, and hash.
  NSError *err = nil;
  Message3 *parsed = [Message3 parseFromData:data error:&err];
  XCTAssertNotNil(parsed);
  XCTAssertNil(err);
  XCTAssertEqual(parsed.optionalFloat, 0.0f);
  XCTAssertNotEqual(signbit(parsed.optionalFloat), 0);
  XCTAssertEqual(parsed.optionalDouble, 0.0);
  XCTAssertNotEqual(signbit(parsed.optionalDouble), 0);
  XCTAssertEqualObjects(msg, parsed);
  XCTAssertEqual([msg hash], [parsed hash]);
  XCTAssertNotEqualObjects(msg, [Message3 message]);

  // mergeFrom: preserves -0.0.
  Message3 *merged = [[Message3 alloc] init];
  [merged mergeFrom:msg];
  XCTAssertNotEqual(signbit(merged.optionalFloat), 0);
  XCTAssertNotEqual(signbit(merged.optionalDouble), 0);
  XCTAssertEqualObjects(merged, msg);
  [merged release];

  // Reflection setters preserve -0.0 as well.
  Message3 *reflected = [[Message3 alloc] init];
  GPBDescriptor *desc = [Message3 descriptor];
  GPBFieldDescriptor *reflectedFloatField =
      [desc fieldWithNumber:Message3_FieldNumber_OptionalFloat];
  GPBFieldDescriptor *reflectedDoubleField =
      [desc fieldWithNumber:Message3_FieldNumber_OptionalDouble];
  XCTAssertNotNil(reflectedFloatField);
  XCTAssertNotNil(reflectedDoubleField);
  GPBSetMessageFloatField(reflected, reflectedFloatField, -0.0f);
  GPBSetMessageDoubleField(reflected, reflectedDoubleField, -0.0);
  XCTAssertNotEqual(signbit(reflected.optionalFloat), 0);
  XCTAssertNotEqual(signbit(reflected.optionalDouble), 0);
  XCTAssertEqualObjects([reflected data], expected);
  [reflected release];

  // Overwriting with +0.0 clears the implicit-presence fields again.
  msg.optionalFloat = 0.0f;
  msg.optionalDouble = 0.0;
  XCTAssertEqual(signbit(msg.optionalFloat), 0);
  XCTAssertEqual(signbit(msg.optionalDouble), 0);
  XCTAssertEqual([[msg data] length], 0U);
  XCTAssertEqualObjects(msg, [Message3 message]);

  // NaN still serializes on implicit-presence fields.
  msg.optionalFloat = NAN;
  msg.optionalDouble = NAN;
  XCTAssertTrue(isnan(msg.optionalFloat));
  XCTAssertTrue(isnan(msg.optionalDouble));
  XCTAssertEqual([[msg data] length], sizeof(expectedBytes));

  [msg release];

  // Proto3 oneof and optional float/double fields also preserve -0.0.
  Message3 *oneofMsg = [[Message3 alloc] init];
  oneofMsg.oneofFloat = -0.0f;
  NSData *oneofData = [oneofMsg data];
  XCTAssertNotNil(oneofData);
  Message3 *oneofParsed = [Message3 parseFromData:oneofData error:&err];
  XCTAssertNil(err);
  XCTAssertEqual(oneofParsed.oOneOfCase, Message3_O_OneOfCase_OneofFloat);
  XCTAssertNotEqual(signbit(oneofParsed.oneofFloat), 0);
  oneofMsg.oneofDouble = -0.0;
  oneofData = [oneofMsg data];
  XCTAssertNotNil(oneofData);
  oneofParsed = [Message3 parseFromData:oneofData error:&err];
  XCTAssertNil(err);
  XCTAssertEqual(oneofParsed.oOneOfCase, Message3_O_OneOfCase_OneofDouble);
  XCTAssertNotEqual(signbit(oneofParsed.oneofDouble), 0);
  [oneofMsg release];

  Message3Optional *optMsg = [[Message3Optional alloc] init];
  optMsg.optionalFloat = -0.0f;
  optMsg.optionalDouble = -0.0;
  NSData *optData = [optMsg data];
  XCTAssertNotNil(optData);
  Message3Optional *optParsed = [Message3Optional parseFromData:optData error:&err];
  XCTAssertNil(err);
  XCTAssertTrue(optParsed.hasOptionalFloat);
  XCTAssertNotEqual(signbit(optParsed.optionalFloat), 0);
  XCTAssertTrue(optParsed.hasOptionalDouble);
  XCTAssertNotEqual(signbit(optParsed.optionalDouble), 0);
  [optMsg release];
}

- (void)testProto2NegativeZeroDefaultValues {
  NegativeZeroDefaults *msg = [[NegativeZeroDefaults alloc] init];

  XCTAssertFalse(msg.hasDefaultNegZeroFloat);
  XCTAssertFalse(msg.hasDefaultNegZeroDouble);
  XCTAssertEqual(msg.defaultNegZeroFloat, 0.0f);
  XCTAssertNotEqual(signbit(msg.defaultNegZeroFloat), 0);
  XCTAssertEqual(msg.defaultNegZeroDouble, 0.0);
  XCTAssertNotEqual(signbit(msg.defaultNegZeroDouble), 0);

  GPBDescriptor *desc = [NegativeZeroDefaults descriptor];
  GPBFieldDescriptor *floatField =
      [desc fieldWithNumber:NegativeZeroDefaults_FieldNumber_DefaultNegZeroFloat];
  GPBFieldDescriptor *doubleField =
      [desc fieldWithNumber:NegativeZeroDefaults_FieldNumber_DefaultNegZeroDouble];
  XCTAssertTrue(floatField.hasDefaultValue);
  XCTAssertNotEqual(signbit(floatField.defaultValue.valueFloat), 0);
  XCTAssertTrue(doubleField.hasDefaultValue);
  XCTAssertNotEqual(signbit(doubleField.defaultValue.valueDouble), 0);

  // Setting to +0.0 overrides the default; clearing restores -0.0.
  msg.defaultNegZeroFloat = 0.0f;
  msg.defaultNegZeroDouble = 0.0;
  XCTAssertTrue(msg.hasDefaultNegZeroFloat);
  XCTAssertEqual(signbit(msg.defaultNegZeroFloat), 0);
  XCTAssertTrue(msg.hasDefaultNegZeroDouble);
  XCTAssertEqual(signbit(msg.defaultNegZeroDouble), 0);
  msg.hasDefaultNegZeroFloat = NO;
  msg.hasDefaultNegZeroDouble = NO;
  XCTAssertNotEqual(signbit(msg.defaultNegZeroFloat), 0);
  XCTAssertNotEqual(signbit(msg.defaultNegZeroDouble), 0);

  // Extensions with [default = -0.0] also preserve -0.0.
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *floatExt = Objc_Protobuf_Tests_extension_NegZeroFloatExtension();
  GPBExtensionDescriptor *doubleExt = Objc_Protobuf_Tests_extension_NegZeroDoubleExtension();
#else
  GPBExtensionDescriptor *floatExt = [UnittestRuntimeProto2Root negZeroFloatExtension];
  GPBExtensionDescriptor *doubleExt = [UnittestRuntimeProto2Root negZeroDoubleExtension];
#endif
  NSNumber *floatExtDefault = [msg getExtension:floatExt];
  NSNumber *doubleExtDefault = [msg getExtension:doubleExt];
  XCTAssertEqual([floatExtDefault floatValue], 0.0f);
  XCTAssertNotEqual(signbit([floatExtDefault floatValue]), 0);
  XCTAssertEqual([doubleExtDefault doubleValue], 0.0);
  XCTAssertNotEqual(signbit([doubleExtDefault doubleValue]), 0);

  [msg release];
}

- (void)testProto3SerializationHandlingOptionals {
  //
  // Proto3 optionals should be just like proto2, zero values also get serialized.
  //

  // @@protoc_objc_autogen: Tests/GPBMessageTests+Serialization.m:proto3_serialize_optional_fields
  // This block of code is generated, do not edit it directly.

  {  // optionalInt32
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalInt32 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalInt32);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalInt64
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalInt64 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalInt64);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalUint32
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalUint32 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalUint32);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalUint64
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalUint64 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalUint64);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalSint32
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalSint32 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalSint32);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalSint64
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalSint64 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalSint64);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalFixed32
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalFixed32 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 5);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalFixed32);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalFixed64
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalFixed64 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 9);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalFixed64);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalSfixed32
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalSfixed32 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 5);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalSfixed32);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalSfixed64
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalSfixed64 = 0;
    data = [msg data];
    XCTAssertEqual(data.length, 9);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalSfixed64);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalFloat
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalFloat = 0.0f;
    data = [msg data];
    XCTAssertEqual(data.length, 5);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalFloat);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalDouble
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalDouble = 0.0;
    data = [msg data];
    XCTAssertEqual(data.length, 9);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalDouble);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalBool
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalBool = NO;
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalBool);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalString
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalString = @"";
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalString);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  {  // optionalBytes
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalBytes = [NSData data];
    data = [msg data];
    XCTAssertEqual(data.length, 2);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalBytes);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }

  //
  // Test doesn't apply to optionalMessage (no groups in proto3).
  //

  {  // optionalEnum
    Message3Optional *msg = [[Message3Optional alloc] init];
    NSData *data = [msg data];
    XCTAssertEqual([data length], 0U);
    msg.optionalEnum = Message3Optional_Enum_Foo;
    data = [msg data];
    XCTAssertEqual(data.length, 3);
    NSError *err = nil;
    Message3Optional *msg2 = [Message3Optional parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertTrue(msg2.hasOptionalEnum);
    XCTAssertEqualObjects(msg, msg2);
    [msg release];
  }
  // @@protoc_objc_autogen_end
}

- (void)testProto2UnknownEnumToUnknownField {
  Message3 *orig = [[Message3 alloc] init];

  orig.optionalEnum = Message3_Enum_Extra3;
  orig.repeatedEnumArray = [GPBEnumArray arrayWithValidationFunction:Message3_Enum_IsValidValue
                                                            rawValue:Message3_Enum_Extra3];
  orig.oneofEnum = Message3_Enum_Extra3;

  NSData *data = [orig data];
  XCTAssertNotNil(data);
  Message2 *msg = [[Message2 alloc] initWithData:data error:NULL];

  // None of the fields should be set.

  XCTAssertFalse(msg.hasOptionalEnum);
  XCTAssertEqual(msg.repeatedEnumArray.count, 0U);
  XCTAssertEqual(msg.oOneOfCase, (int32_t)Message3_O_OneOfCase_GPBUnsetOneOfCase);

  // All the values should be in unknown fields.

  GPBUnknownFields *ufs = [[GPBUnknownFields alloc] initFromMessage:msg];
  XCTAssertEqual(ufs.count, 3U);
  uint64_t varint;
  XCTAssertTrue([ufs getFirst:Message2_FieldNumber_OptionalEnum varint:&varint]);
  XCTAssertEqual(varint, (uint64_t)Message3_Enum_Extra3);
  XCTAssertTrue([ufs getFirst:Message2_FieldNumber_RepeatedEnumArray varint:&varint]);
  XCTAssertEqual(varint, (uint64_t)Message3_Enum_Extra3);
  XCTAssertTrue([ufs getFirst:Message2_FieldNumber_OneofEnum varint:&varint]);
  XCTAssertEqual(varint, (uint64_t)Message3_Enum_Extra3);
  [ufs release];

  [msg release];
  [orig release];
}

- (void)testProto3UnknownEnumPreserving {
  UnknownEnumsMyMessagePlusExtra *orig = [UnknownEnumsMyMessagePlusExtra message];

  orig.e = UnknownEnumsMyEnumPlusExtra_EExtra;
  orig.repeatedEArray =
      [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnumPlusExtra_IsValidValue
                                       rawValue:UnknownEnumsMyEnumPlusExtra_EExtra];
  orig.repeatedPackedEArray =
      [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnumPlusExtra_IsValidValue
                                       rawValue:UnknownEnumsMyEnumPlusExtra_EExtra];
  orig.oneofE1 = UnknownEnumsMyEnumPlusExtra_EExtra;

  // Everything should be there via raw values.

  NSData *data = [orig data];
  XCTAssertNotNil(data);
  UnknownEnumsMyMessage *msg = [UnknownEnumsMyMessage parseFromData:data error:NULL];

  XCTAssertEqual(msg.e, UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual(UnknownEnumsMyMessage_E_RawValue(msg), UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(msg.repeatedEArray.count, 1U);
  XCTAssertEqual([msg.repeatedEArray valueAtIndex:0],
                 UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual([msg.repeatedEArray rawValueAtIndex:0],
                 (UnknownEnumsMyEnum)UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(msg.repeatedPackedEArray.count, 1U);
  XCTAssertEqual([msg.repeatedPackedEArray valueAtIndex:0],
                 UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual([msg.repeatedPackedEArray rawValueAtIndex:0],
                 (UnknownEnumsMyEnum)UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(msg.oneofE1, UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual(UnknownEnumsMyMessage_OneofE1_RawValue(msg), UnknownEnumsMyEnumPlusExtra_EExtra);

  // Everything should go out and come back.

  data = [msg data];
  orig = [UnknownEnumsMyMessagePlusExtra parseFromData:data error:NULL];

  XCTAssertEqual(orig.e, UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(orig.repeatedEArray.count, 1U);
  XCTAssertEqual([orig.repeatedEArray valueAtIndex:0], UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(orig.repeatedPackedEArray.count, 1U);
  XCTAssertEqual([orig.repeatedPackedEArray valueAtIndex:0], UnknownEnumsMyEnumPlusExtra_EExtra);
  XCTAssertEqual(orig.oneofE1, UnknownEnumsMyEnumPlusExtra_EExtra);
}

// @@protoc_objc_autogen: Tests/GPBMessageTests+Serialization.m:roundtrip_oneofs
// This block of code is generated, do not edit it directly.

- (void)testProto2RoundTripOneof {
  Message2_OneofGroup *group = [[Message2_OneofGroup alloc] init];
  XCTAssertNotNil(group);
  group.a = 777;
  Message2 *subMessage = [[Message2 alloc] init];
  XCTAssertNotNil(subMessage);
  subMessage.optionalInt32 = 666;

  {  // oneofInt32
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofInt32 = 1;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofInt32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofInt32);
    XCTAssertEqual(msg.oneofInt32, 1);
    [orig release];
  }

  {  // oneofInt64
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofInt64 = 2;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofInt64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofInt64);
    XCTAssertEqual(msg.oneofInt64, 2);
    [orig release];
  }

  {  // oneofUint32
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofUint32 = 3U;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofUint32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofUint32);
    XCTAssertEqual(msg.oneofUint32, 3U);
    [orig release];
  }

  {  // oneofUint64
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofUint64 = 4U;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofUint64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofUint64);
    XCTAssertEqual(msg.oneofUint64, 4U);
    [orig release];
  }

  {  // oneofSint32
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofSint32 = 5;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofSint32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofSint32);
    XCTAssertEqual(msg.oneofSint32, 5);
    [orig release];
  }

  {  // oneofSint64
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofSint64 = 6;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofSint64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofSint64);
    XCTAssertEqual(msg.oneofSint64, 6);
    [orig release];
  }

  {  // oneofFixed32
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofFixed32 = 7U;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofFixed32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofFixed32);
    XCTAssertEqual(msg.oneofFixed32, 7U);
    [orig release];
  }

  {  // oneofFixed64
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofFixed64 = 8U;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofFixed64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofFixed64);
    XCTAssertEqual(msg.oneofFixed64, 8U);
    [orig release];
  }

  {  // oneofSfixed32
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofSfixed32 = 9;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofSfixed32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofSfixed32);
    XCTAssertEqual(msg.oneofSfixed32, 9);
    [orig release];
  }

  {  // oneofSfixed64
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofSfixed64 = 10;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofSfixed64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofSfixed64);
    XCTAssertEqual(msg.oneofSfixed64, 10);
    [orig release];
  }

  {  // oneofFloat
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofFloat = 11.0f;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofFloat);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofFloat);
    XCTAssertEqual(msg.oneofFloat, 11.0f);
    [orig release];
  }

  {  // oneofDouble
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofDouble = 12.0;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofDouble);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofDouble);
    XCTAssertEqual(msg.oneofDouble, 12.0);
    [orig release];
  }

  {  // oneofBool
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofBool = NO;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofBool);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofBool);
    XCTAssertEqual(msg.oneofBool, NO);
    [orig release];
  }

  {  // oneofString
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofString = @"foo";
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofString);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofString);
    XCTAssertEqualObjects(msg.oneofString, @"foo");
    [orig release];
  }

  {  // oneofBytes
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofBytes = [@"bar" dataUsingEncoding:NSUTF8StringEncoding];
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofBytes);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofBytes);
    XCTAssertEqualObjects(msg.oneofBytes, [@"bar" dataUsingEncoding:NSUTF8StringEncoding]);
    [orig release];
  }

  {  // oneofGroup
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofGroup = group;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofGroup);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofGroup);
    XCTAssertEqualObjects(msg.oneofGroup, group);
    [orig release];
  }

  {  // oneofMessage
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofMessage = subMessage;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofMessage);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofMessage);
    XCTAssertEqualObjects(msg.oneofMessage, subMessage);
    [orig release];
  }

  {  // oneofEnum
    Message2 *orig = [[Message2 alloc] init];
    orig.oneofEnum = Message2_Enum_Bar;
    XCTAssertEqual(orig.oOneOfCase, Message2_O_OneOfCase_OneofEnum);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message2 *msg = [Message2 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message2_O_OneOfCase_OneofEnum);
    XCTAssertEqual(msg.oneofEnum, Message2_Enum_Bar);
    [orig release];
  }

  [group release];
  [subMessage release];
}

- (void)testProto3RoundTripOneof {
  Message3 *subMessage = [[Message3 alloc] init];
  XCTAssertNotNil(subMessage);
  subMessage.optionalInt32 = 666;

  {  // oneofInt32
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofInt32 = 1;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofInt32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofInt32);
    XCTAssertEqual(msg.oneofInt32, 1);
    [orig release];
  }

  {  // oneofInt64
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofInt64 = 2;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofInt64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofInt64);
    XCTAssertEqual(msg.oneofInt64, 2);
    [orig release];
  }

  {  // oneofUint32
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofUint32 = 3U;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofUint32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofUint32);
    XCTAssertEqual(msg.oneofUint32, 3U);
    [orig release];
  }

  {  // oneofUint64
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofUint64 = 4U;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofUint64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofUint64);
    XCTAssertEqual(msg.oneofUint64, 4U);
    [orig release];
  }

  {  // oneofSint32
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofSint32 = 5;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofSint32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofSint32);
    XCTAssertEqual(msg.oneofSint32, 5);
    [orig release];
  }

  {  // oneofSint64
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofSint64 = 6;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofSint64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofSint64);
    XCTAssertEqual(msg.oneofSint64, 6);
    [orig release];
  }

  {  // oneofFixed32
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofFixed32 = 7U;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofFixed32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofFixed32);
    XCTAssertEqual(msg.oneofFixed32, 7U);
    [orig release];
  }

  {  // oneofFixed64
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofFixed64 = 8U;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofFixed64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofFixed64);
    XCTAssertEqual(msg.oneofFixed64, 8U);
    [orig release];
  }

  {  // oneofSfixed32
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofSfixed32 = 9;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofSfixed32);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofSfixed32);
    XCTAssertEqual(msg.oneofSfixed32, 9);
    [orig release];
  }

  {  // oneofSfixed64
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofSfixed64 = 10;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofSfixed64);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofSfixed64);
    XCTAssertEqual(msg.oneofSfixed64, 10);
    [orig release];
  }

  {  // oneofFloat
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofFloat = 11.0f;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofFloat);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofFloat);
    XCTAssertEqual(msg.oneofFloat, 11.0f);
    [orig release];
  }

  {  // oneofDouble
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofDouble = 12.0;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofDouble);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofDouble);
    XCTAssertEqual(msg.oneofDouble, 12.0);
    [orig release];
  }

  {  // oneofBool
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofBool = YES;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofBool);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofBool);
    XCTAssertEqual(msg.oneofBool, YES);
    [orig release];
  }

  {  // oneofString
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofString = @"foo";
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofString);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofString);
    XCTAssertEqualObjects(msg.oneofString, @"foo");
    [orig release];
  }

  {  // oneofBytes
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofBytes = [@"bar" dataUsingEncoding:NSUTF8StringEncoding];
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofBytes);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofBytes);
    XCTAssertEqualObjects(msg.oneofBytes, [@"bar" dataUsingEncoding:NSUTF8StringEncoding]);
    [orig release];
  }

  // Not "group" in proto3.

  {  // oneofMessage
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofMessage = subMessage;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofMessage);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofMessage);
    XCTAssertEqualObjects(msg.oneofMessage, subMessage);
    [orig release];
  }

  {  // oneofEnum
    Message3 *orig = [[Message3 alloc] init];
    orig.oneofEnum = Message3_Enum_Bar;
    XCTAssertEqual(orig.oOneOfCase, Message3_O_OneOfCase_OneofEnum);
    NSData *data = [orig data];
    XCTAssertNotNil(data);
    Message3 *msg = [Message3 parseFromData:data error:NULL];
    XCTAssertEqual(msg.oOneOfCase, Message3_O_OneOfCase_OneofEnum);
    XCTAssertEqual(msg.oneofEnum, Message3_Enum_Bar);
    [orig release];
  }

  [subMessage release];
}
// @@protoc_objc_autogen_end

- (void)testPackedUnpackedMessageParsing {
  // packed is optional, a repeated field should parse when packed or unpacked.

  TestPackedTypes *packedOrig = [TestPackedTypes message];
  TestUnpackedTypes *unpackedOrig = [TestUnpackedTypes message];
  [self setPackedFields:packedOrig repeatedCount:4];
  [self setUnpackedFields:unpackedOrig repeatedCount:4];

  NSData *packedData = [packedOrig data];
  NSData *unpackedData = [unpackedOrig data];
  XCTAssertNotNil(packedData);
  XCTAssertNotNil(unpackedData);
  XCTAssertNotEqualObjects(packedData, unpackedData,
                           @"Data should differ (packed vs unpacked) use");

  NSError *error = nil;
  TestPackedTypes *packedParse = [TestPackedTypes parseFromData:unpackedData error:&error];
  XCTAssertNotNil(packedParse);
  XCTAssertNil(error);
  XCTAssertEqualObjects(packedParse, packedOrig);

  error = nil;
  TestUnpackedTypes *unpackedParsed = [TestUnpackedTypes parseFromData:packedData error:&error];
  XCTAssertNotNil(unpackedParsed);
  XCTAssertNil(error);
  XCTAssertEqualObjects(unpackedParsed, unpackedOrig);
}

- (void)testPackedUnpackedExtensionParsing {
  // packed is optional, a repeated extension should parse when packed or
  // unpacked.

  TestPackedExtensions *packedOrig = [TestPackedExtensions message];
  TestUnpackedExtensions *unpackedOrig = [TestUnpackedExtensions message];
  [self setPackedExtensions:packedOrig repeatedCount:kGPBDefaultRepeatCount];
  [self setUnpackedExtensions:unpackedOrig repeatedCount:kGPBDefaultRepeatCount];

  NSData *packedData = [packedOrig data];
  NSData *unpackedData = [unpackedOrig data];
  XCTAssertNotNil(packedData);
  XCTAssertNotNil(unpackedData);
  XCTAssertNotEqualObjects(packedData, unpackedData,
                           @"Data should differ (packed vs unpacked) use");

  NSError *error = nil;
  TestPackedExtensions *packedParse =
      [TestPackedExtensions parseFromData:unpackedData
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
                        extensionRegistry:Objc_Protobuf_Tests_UnittestRoot_Registry()
#else
                        extensionRegistry:[UnittestRoot extensionRegistry]
#endif
                                    error:&error];
  XCTAssertNotNil(packedParse);
  XCTAssertNil(error);
  XCTAssertEqualObjects(packedParse, packedOrig);

  error = nil;
  TestUnpackedExtensions *unpackedParsed =
      [TestUnpackedExtensions parseFromData:packedData
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
                          extensionRegistry:Objc_Protobuf_Tests_UnittestRoot_Registry()
#else
                          extensionRegistry:[UnittestRoot extensionRegistry]
#endif
                                      error:&error];
  XCTAssertNotNil(unpackedParsed);
  XCTAssertNil(error);
  XCTAssertEqualObjects(unpackedParsed, unpackedOrig);
}

- (void)testPackedExtensionVsFieldParsing {
  // Extensions and fields end up on the wire the same way, so they can parse
  // each other.

  TestPackedTypes *fieldsOrig = [TestPackedTypes message];
  TestPackedExtensions *extsOrig = [TestPackedExtensions message];
  [self setPackedFields:fieldsOrig repeatedCount:kGPBDefaultRepeatCount];
  [self setPackedExtensions:extsOrig repeatedCount:kGPBDefaultRepeatCount];

  NSData *fieldsData = [fieldsOrig data];
  NSData *extsData = [extsOrig data];
  XCTAssertNotNil(fieldsData);
  XCTAssertNotNil(extsData);
  XCTAssertEqualObjects(fieldsData, extsData);

  NSError *error = nil;
  TestPackedTypes *fieldsParse = [TestPackedTypes parseFromData:extsData error:&error];
  XCTAssertNotNil(fieldsParse);
  XCTAssertNil(error);
  XCTAssertEqualObjects(fieldsParse, fieldsOrig);

  error = nil;
  TestPackedExtensions *extsParse =
      [TestPackedExtensions parseFromData:fieldsData
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
                        extensionRegistry:Objc_Protobuf_Tests_UnittestRoot_Registry()
#else
                        extensionRegistry:[UnittestRoot extensionRegistry]
#endif
                                    error:&error];
  XCTAssertNotNil(extsParse);
  XCTAssertNil(error);
  XCTAssertEqualObjects(extsParse, extsOrig);
}

- (void)testUnpackedExtensionVsFieldParsing {
  // Extensions and fields end up on the wire the same way, so they can parse
  // each other.

  TestUnpackedTypes *fieldsOrig = [TestUnpackedTypes message];
  TestUnpackedExtensions *extsOrig = [TestUnpackedExtensions message];
  [self setUnpackedFields:fieldsOrig repeatedCount:3];
  [self setUnpackedExtensions:extsOrig repeatedCount:3];
  XCTAssertEqual([extsOrig serializedSize], [fieldsOrig serializedSize]);

  NSData *fieldsData = [fieldsOrig data];
  NSData *extsData = [extsOrig data];
  XCTAssertNotNil(fieldsData);
  XCTAssertNotNil(extsData);
  XCTAssertEqualObjects(fieldsData, extsData);

  TestUnpackedTypes *fieldsParse = [TestUnpackedTypes parseFromData:extsData error:NULL];
  XCTAssertNotNil(fieldsParse);
  XCTAssertEqualObjects(fieldsParse, fieldsOrig);

  TestUnpackedExtensions *extsParse =
      [TestUnpackedExtensions parseFromData:fieldsData
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
                          extensionRegistry:Objc_Protobuf_Tests_UnittestRoot_Registry()
#else
                          extensionRegistry:[UnittestRoot extensionRegistry]
#endif
                                      error:NULL];
  XCTAssertNotNil(extsParse);
  XCTAssertEqualObjects(extsParse, extsOrig);
}

- (void)testErrorSubsectionInvalidLimit {
  NSData *data = DataFromCStr("\x0A\x08\x0A\x07\x12\x04\x72\x02\x4B\x50\x12\x04\x72\x02\x4B\x50");
  NSError *error = nil;
  NestedTestAllTypes *msg = [NestedTestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidSubsectionLimit);
}

- (void)testErrorSubsectionLimitReached {
  NSData *data = DataFromCStr("\x0A\x06\x12\x03\x72\x02\x4B\x50");
  NSError *error = nil;
  NestedTestAllTypes *msg = [NestedTestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorSubsectionLimitReached);
}

- (void)testErrorInvalidVarint {
  NSData *data = DataFromCStr("\x72\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF");
  NSError *error = nil;
  TestAllTypes *msg = [TestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidVarInt);
}

- (void)testErrorInvalidUTF8 {
  NSData *data = DataFromCStr("\x72\x04\xF4\xFF\xFF\xFF");
  NSError *error = nil;
  TestAllTypes *msg = [TestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidUTF8);
}

- (void)testErrorInvalidSize {
  NSData *data = DataFromCStr("\x72\x03\x4B\x50");
  NSError *error = nil;
  NestedTestAllTypes *msg = [NestedTestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidSize);
}

- (void)testErrorInvalidTag {
  NSData *data = DataFromCStr("\x0F");
  NSError *error = nil;
  NestedTestAllTypes *msg = [NestedTestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidTag);
}

- (void)testZeroFieldNum {
  // These are ConformanceTestSuite::TestIllegalTags.

  const char *tests[] = {"\1DEADBEEF", "\2\1\1", "\3\4", "\5DEAD"};

  for (size_t i = 0; i < GPBARRAYSIZE(tests); ++i) {
    NSData *data = DataFromCStr(tests[i]);

    {
      // Message from proto2 syntax file
      NSError *error = nil;
      Message2 *msg = [Message2 parseFromData:data error:&error];
      XCTAssertNil(msg, @"i = %zd", i);
      XCTAssertNotNil(error, @"i = %zd", i);
      XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain, @"i = %zd", i);
      XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidTag, @"i = %zd", i);
    }

    {
      // Message from proto3 syntax file
      NSError *error = nil;
      Message3 *msg = [Message3 parseFromData:data error:&error];
      XCTAssertNil(msg, @"i = %zd", i);
      XCTAssertNotNil(error, @"i = %zd", i);
      XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain, @"i = %zd", i);
      XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidTag, @"i = %zd", i);
    }
  }
}

- (void)testErrorRecursionDepthReached {
  NSData *data = DataFromCStr("\x0A\xF2\x01\x0A\xEF\x01\x0A\xEC\x01\x0A\xE9\x01\x0A\xE6\x01"
                              "\x0A\xE3\x01\x0A\xE0\x01\x0A\xDD\x01\x0A\xDA\x01\x0A\xD7\x01"
                              "\x0A\xD4\x01\x0A\xD1\x01\x0A\xCE\x01\x0A\xCB\x01\x0A\xC8\x01"
                              "\x0A\xC5\x01\x0A\xC2\x01\x0A\xBF\x01\x0A\xBC\x01\x0A\xB9\x01"
                              "\x0A\xB6\x01\x0A\xB3\x01\x0A\xB0\x01\x0A\xAD\x01\x0A\xAA\x01"
                              "\x0A\xA7\x01\x0A\xA4\x01\x0A\xA1\x01\x0A\x9E\x01\x0A\x9B\x01"
                              "\x0A\x98\x01\x0A\x95\x01\x0A\x92\x01\x0A\x8F\x01\x0A\x8C\x01"
                              "\x0A\x89\x01\x0A\x86\x01\x0A\x83\x01\x0A\x80\x01\x0A\x7E"
                              "\x0A\x7C\x0A\x7A\x0A\x78\x0A\x76\x0A\x74\x0A\x72\x0A\x70"
                              "\x0A\x6E\x0A\x6C\x0A\x6A\x0A\x68\x0A\x66\x0A\x64\x0A\x62"
                              "\x0A\x60\x0A\x5E\x0A\x5C\x0A\x5A\x0A\x58\x0A\x56\x0A\x54"
                              "\x0A\x52\x0A\x50\x0A\x4E\x0A\x4C\x0A\x4A\x0A\x48\x0A\x46"
                              "\x0A\x44\x0A\x42\x0A\x40\x0A\x3E\x0A\x3C\x0A\x3A\x0A\x38"
                              "\x0A\x36\x0A\x34\x0A\x32\x0A\x30\x0A\x2E\x0A\x2C\x0A\x2A"
                              "\x0A\x28\x0A\x26\x0A\x24\x0A\x22\x0A\x20\x0A\x1E\x0A\x1C"
                              "\x0A\x1A\x0A\x18\x0A\x16\x0A\x14\x0A\x12\x0A\x10\x0A\x0E"
                              "\x0A\x0C\x0A\x0A\x0A\x08\x0A\x06\x12\x04\x72\x02\x4B\x50");
  NSError *error = nil;
  NestedTestAllTypes *msg = [NestedTestAllTypes parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorRecursionDepthExceeded);
}

- (void)testParseDelimitedDataOver2GB {
  NSData *data = DataFromCStr("\xFF\xFF\xFF\xFF\x0F\x01\x02\0x3");  // Don't need all the bytes
  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:data];
  NSError *error;
  GPBMessage *result = [GPBMessage parseDelimitedFromCodedInputStream:input
                                                    extensionRegistry:nil
                                                                error:&error];
  XCTAssertNil(result);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidSize);
}

#ifdef DEBUG
- (void)testErrorMissingRequiredField {
  NSData *data = DataFromCStr("");
  NSError *error = nil;
  TestRequired *msg = [TestRequired parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBMessageErrorDomain);
  XCTAssertEqual(error.code, GPBMessageErrorCodeMissingRequiredField);
}
#endif

#pragma mark - Subset from from map_tests.cc

// TEST(GeneratedMapFieldTest, StandardWireFormat)
- (void)testMap_StandardWireFormat {
  NSData *data = DataFromCStr("\x0A\x04\x08\x01\x10\x01");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:1]);
  XCTAssertEqual(val, 1);

  [msg release];
}

// TEST(GeneratedMapFieldTest, UnorderedWireFormat)
- (void)testMap_UnorderedWireFormat {
  // put value before key in wire format
  NSData *data = DataFromCStr("\x0A\x04\x10\x01\x08\x02");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:2]);
  XCTAssertEqual(val, 1);

  [msg release];
}

// TEST(GeneratedMapFieldTest, DuplicatedKeyWireFormat)
- (void)testMap_DuplicatedKeyWireFormat {
  // Two key fields in wire format
  NSData *data = DataFromCStr("\x0A\x06\x08\x01\x08\x02\x10\x01");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:2]);
  XCTAssertEqual(val, 1);

  [msg release];
}

// TEST(GeneratedMapFieldTest, DuplicatedValueWireFormat)
- (void)testMap_DuplicatedValueWireFormat {
  // Two value fields in wire format
  NSData *data = DataFromCStr("\x0A\x06\x08\x01\x10\x01\x10\x02");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:1]);
  XCTAssertEqual(val, 2);

  [msg release];
}

// TEST(GeneratedMapFieldTest, MissedKeyWireFormat)
- (void)testMap_MissedKeyWireFormat {
  // No key field in wire format
  NSData *data = DataFromCStr("\x0A\x02\x10\x01");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:0]);
  XCTAssertEqual(val, 1);

  [msg release];
}

// TEST(GeneratedMapFieldTest, MissedValueWireFormat)
- (void)testMap_MissedValueWireFormat {
  // No value field in wire format
  NSData *data = DataFromCStr("\x0A\x02\x08\x01");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:1]);
  XCTAssertEqual(val, 0);

  [msg release];
}

// TEST(GeneratedMapFieldTest, UnknownFieldWireFormat)
- (void)testMap_UnknownFieldWireFormat {
  // Unknown field in wire format
  NSData *data = DataFromCStr("\x0A\x06\x08\x02\x10\x03\x18\x01");

  TestMap *msg = [[TestMap alloc] initWithData:data error:NULL];
  XCTAssertEqual(msg.mapInt32Int32.count, 1U);
  int32_t val = 666;
  XCTAssertTrue([msg.mapInt32Int32 getInt32:&val forKey:2]);
  XCTAssertEqual(val, 3);

  [msg release];
}

// TEST(GeneratedMapFieldTest, CorruptedWireFormat)
- (void)testMap_CorruptedWireFormat {
  // corrupted data in wire format
  NSData *data = DataFromCStr("\x0A\x06\x08\x02\x11\x03");

  NSError *error = nil;
  TestMap *msg = [TestMap parseFromData:data error:&error];
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidSubsectionLimit);
}

- (void)testMap_CorruptedWireFormatWithObjectKeyAndValues {
  // Use 20-byte ASCII payloads so NSString / NSData allocations are heap-backed (not tagged
  // pointers), exercising release and nil-reset paths when GPBDictionaryReadEntry throws.
  const uint8_t kHeapKey[] = "heap_allocated_key_1";
  const uint8_t kHeapVal[] = "heap_allocated_val_1";

  // Helper to wrap raw map-entry bytes under a given field tag (1 or 2 bytes).
  NSData * (^wrapEntry)(const uint8_t *, size_t, NSData *) =
      ^NSData *(const uint8_t *tagBytes, size_t tagLen, NSData *entryBody) {
        NSMutableData *out = [NSMutableData dataWithBytes:tagBytes length:tagLen];
        uint8_t len = (uint8_t)entryBody.length;
        [out appendBytes:&len length:1];
        [out appendData:entryBody];
        return out;
      };

  // Field 14: map<string, string> (tag 0x72).
  const uint8_t kStrStrTag[] = {0x72};
  {
    // Valid key followed by invalid UTF-8 value.
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyHdr[] = {0x0a, 20};
    [entry appendBytes:keyHdr length:sizeof(keyHdr)];
    [entry appendBytes:kHeapKey length:20];
    const uint8_t badVal[] = {0x12, 0x02, 0xff, 0xfe};
    [entry appendBytes:badVal length:sizeof(badVal)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrStrTag, sizeof(kStrStrTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
    XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidUTF8);
  }

  {
    // Duplicate key: first valid, second invalid UTF-8 (guards against double-release on throw).
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyHdr[] = {0x0a, 20};
    [entry appendBytes:keyHdr length:sizeof(keyHdr)];
    [entry appendBytes:kHeapKey length:20];
    const uint8_t badKey[] = {0x0a, 0x01, 0xff};
    [entry appendBytes:badKey length:sizeof(badKey)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrStrTag, sizeof(kStrStrTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
    XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidUTF8);
  }

  {
    // Reverse order: valid value followed by invalid UTF-8 key.
    NSMutableData *entry = [NSMutableData data];
    const uint8_t valHdr[] = {0x12, 20};
    [entry appendBytes:valHdr length:sizeof(valHdr)];
    [entry appendBytes:kHeapVal length:20];
    const uint8_t badKey[] = {0x0a, 0x01, 0xff};
    [entry appendBytes:badKey length:sizeof(badKey)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrStrTag, sizeof(kStrStrTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
    XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidUTF8);
  }

  {
    // Valid key and value followed by malformed unknown field (truncated varint).
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyHdr[] = {0x0a, 20};
    [entry appendBytes:keyHdr length:sizeof(keyHdr)];
    [entry appendBytes:kHeapKey length:20];
    const uint8_t valHdr[] = {0x12, 20};
    [entry appendBytes:valHdr length:sizeof(valHdr)];
    [entry appendBytes:kHeapVal length:20];
    const uint8_t badUnknown[] = {0x18, 0x80};
    [entry appendBytes:badUnknown length:sizeof(badUnknown)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrStrTag, sizeof(kStrStrTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  }

  // Field 15: map<int32, bytes> (tag 0x7a).
  const uint8_t kIntBytesTag[] = {0x7a};
  {
    // Duplicate bytes value: first valid, second truncated (guards against double-release on
    // throw).
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyAndVal1Hdr[] = {0x08, 0x01, 0x12, 20};
    [entry appendBytes:keyAndVal1Hdr length:sizeof(keyAndVal1Hdr)];
    [entry appendBytes:kHeapVal length:20];
    const uint8_t truncatedVal2[] = {0x12, 0x20, 'x'};
    [entry appendBytes:truncatedVal2 length:sizeof(truncatedVal2)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kIntBytesTag, sizeof(kIntBytesTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  }

  // Field 18: map<string, ForeignMessage> (tag 0x92, 0x01).
  const uint8_t kStrMsgTag[] = {0x92, 0x01};
  {
    // Valid key followed by submessage with truncated varint.
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyHdr[] = {0x0a, 20};
    [entry appendBytes:keyHdr length:sizeof(keyHdr)];
    [entry appendBytes:kHeapKey length:20];
    const uint8_t badSubMsg[] = {0x12, 0x02, 0x08, 0x80};
    [entry appendBytes:badSubMsg length:sizeof(badSubMsg)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrMsgTag, sizeof(kStrMsgTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  }

  {
    // Valid key + valid submessage followed by throwing duplicate submessage.
    NSMutableData *entry = [NSMutableData data];
    const uint8_t keyHdr[] = {0x0a, 20};
    [entry appendBytes:keyHdr length:sizeof(keyHdr)];
    [entry appendBytes:kHeapKey length:20];
    const uint8_t goodThenBadSubMsg[] = {0x12, 0x02, 0x08, 0x01, 0x12, 0x02, 0x08, 0x80};
    [entry appendBytes:goodThenBadSubMsg length:sizeof(goodThenBadSubMsg)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrMsgTag, sizeof(kStrMsgTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
  }

  {
    // Valid submessage followed by throwing invalid UTF-8 key.
    NSMutableData *entry = [NSMutableData data];
    const uint8_t goodSubMsg[] = {0x12, 0x02, 0x08, 0x01};
    [entry appendBytes:goodSubMsg length:sizeof(goodSubMsg)];
    const uint8_t badKey[] = {0x0a, 0x01, 0xff};
    [entry appendBytes:badKey length:sizeof(badKey)];

    NSError *error = nil;
    XCTAssertNil([TestMap parseFromData:wrapEntry(kStrMsgTag, sizeof(kStrMsgTag), entry)
                                  error:&error]);
    XCTAssertEqualObjects(error.domain, GPBCodedInputStreamErrorDomain);
    XCTAssertEqual(error.code, GPBCodedInputStreamErrorInvalidUTF8);
  }
}

- (void)testMap_DuplicateValueSubmessageInSingleEntryMerges {
  // Helper that wraps a MapEntry payload under a TestMap map field number.
  NSData * (^wrapMapEntry)(int32_t, NSData *) = ^NSData *(int32_t fieldNumber, NSData *entryData) {
    NSOutputStream *rawOut = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream *stream = [[GPBCodedOutputStream alloc] initWithOutputStream:rawOut];
    [stream writeBytes:fieldNumber value:entryData];
    [stream flush];
    [stream release];
    return [rawOut propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
  };

  NSData * (^buildEntry)(void (^)(GPBCodedOutputStream *)) =
      ^NSData *(void (^writer)(GPBCodedOutputStream *)) {
        NSOutputStream *rawOut = [NSOutputStream outputStreamToMemory];
        GPBCodedOutputStream *stream = [[GPBCodedOutputStream alloc] initWithOutputStream:rawOut];
        writer(stream);
        [stream flush];
        [stream release];
        return [rawOut propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
      };

  // 1. map<string, ForeignMessage> (field 18): duplicate value tags inside one MapEntry merge.
  {
    ForeignMessage *part1 = [ForeignMessage message];
    part1.c = 10;
    ForeignMessage *part2 = [ForeignMessage message];
    part2.d = 20;
    ForeignMessage *part3 = [ForeignMessage message];
    part3.c = 30;
    ForeignMessage *emptyPart = [ForeignMessage message];

    NSData *entry = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeString:1 value:@"k"];
      [s writeMessage:2 value:part1];
      [s writeMessage:2 value:part2];
      [s writeMessage:2 value:part3];
      [s writeMessage:2 value:emptyPart];
    });
    NSError *error = nil;
    TestMap *msg =
        [TestMap parseFromData:wrapMapEntry(TestMap_FieldNumber_MapStringForeignMessage, entry)
                         error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);
    ForeignMessage *val = msg.mapStringForeignMessage[@"k"];
    XCTAssertNotNil(val);
    XCTAssertTrue(val.hasC);
    XCTAssertEqual(val.c, 30);
    XCTAssertTrue(val.hasD);
    XCTAssertEqual(val.d, 20);
  }

  // 2. map<int32, ForeignMessage> (field 17): interleaved (value1, key, value2) and missing key
  //    (value1, value2) both merge inside a single MapEntry.
  {
    ForeignMessage *part1 = [ForeignMessage message];
    part1.c = 11;
    ForeignMessage *part2 = [ForeignMessage message];
    part2.d = 22;

    NSData *interleavedEntry = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeMessage:2 value:part1];
      [s writeInt32:1 value:7];
      [s writeMessage:2 value:part2];
    });
    NSData *missingKeyEntry = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeMessage:2 value:part1];
      [s writeMessage:2 value:part2];
    });
    NSMutableData *wire = [NSMutableData data];
    [wire appendData:wrapMapEntry(TestMap_FieldNumber_MapInt32ForeignMessage, interleavedEntry)];
    [wire appendData:wrapMapEntry(TestMap_FieldNumber_MapInt32ForeignMessage, missingKeyEntry)];

    NSError *error = nil;
    TestMap *msg = [TestMap parseFromData:wire error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);

    ForeignMessage *val7 = [msg.mapInt32ForeignMessage objectForKey:7];
    XCTAssertNotNil(val7);
    XCTAssertEqual(val7.c, 11);
    XCTAssertEqual(val7.d, 22);

    ForeignMessage *val0 = [msg.mapInt32ForeignMessage objectForKey:0];
    XCTAssertNotNil(val0);
    XCTAssertEqual(val0.c, 11);
    XCTAssertEqual(val0.d, 22);
  }

  // 3. map<int32, TestAllTypes> (field 19): repeated fields and nested submessages merge across
  //    duplicate value tags inside a single MapEntry.
  {
    TestAllTypes *part1 = [TestAllTypes message];
    [part1.repeatedInt32Array addValue:1];
    part1.optionalNestedMessage.bb = 100;
    part1.optionalForeignMessage.c = 7;
    TestAllTypes *part2 = [TestAllTypes message];
    [part2.repeatedInt32Array addValue:2];
    part2.optionalInt32 = 42;
    part2.optionalForeignMessage.d = 8;

    NSData *entry = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeInt32:1 value:5];
      [s writeMessage:2 value:part1];
      [s writeMessage:2 value:part2];
    });
    NSError *error = nil;
    TestMap *msg = [TestMap parseFromData:wrapMapEntry(TestMap_FieldNumber_MapInt32AllTypes, entry)
                                    error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);
    TestAllTypes *val = [msg.mapInt32AllTypes objectForKey:5];
    XCTAssertNotNil(val);
    XCTAssertEqual(val.repeatedInt32Array.count, (NSUInteger)2);
    XCTAssertEqual([val.repeatedInt32Array valueAtIndex:0], 1);
    XCTAssertEqual([val.repeatedInt32Array valueAtIndex:1], 2);
    XCTAssertTrue(val.hasOptionalNestedMessage);
    XCTAssertEqual(val.optionalNestedMessage.bb, 100);
    XCTAssertTrue(val.hasOptionalForeignMessage);
    XCTAssertEqual(val.optionalForeignMessage.c, 7);
    XCTAssertEqual(val.optionalForeignMessage.d, 8);
    XCTAssertTrue(val.hasOptionalInt32);
    XCTAssertEqual(val.optionalInt32, 42);
  }

  // 4. Separate MapEntry messages with the same key must still replace (last entry wins), NOT
  //    merge.
  {
    ForeignMessage *first = [ForeignMessage message];
    first.c = 10;
    ForeignMessage *second = [ForeignMessage message];
    second.d = 20;

    NSData *entry1 = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeString:1 value:@"same"];
      [s writeMessage:2 value:first];
    });
    NSData *entry2 = buildEntry(^(GPBCodedOutputStream *s) {
      [s writeString:1 value:@"same"];
      [s writeMessage:2 value:second];
    });
    NSMutableData *wire = [NSMutableData data];
    [wire appendData:wrapMapEntry(TestMap_FieldNumber_MapStringForeignMessage, entry1)];
    [wire appendData:wrapMapEntry(TestMap_FieldNumber_MapStringForeignMessage, entry2)];

    NSError *error = nil;
    TestMap *msg = [TestMap parseFromData:wire error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);
    ForeignMessage *val = msg.mapStringForeignMessage[@"same"];
    XCTAssertNotNil(val);
    XCTAssertFalse(val.hasC);
    XCTAssertTrue(val.hasD);
    XCTAssertEqual(val.d, 20);
  }
}

// TEST(GeneratedMapFieldTest, Proto2UnknownEnum)
- (void)testMap_Proto2UnknownEnum {
  TestEnumMapPlusExtra *orig = [[TestEnumMapPlusExtra alloc] init];

  orig.knownMapField = [[[GPBInt32EnumDictionary alloc]
      initWithValidationFunction:Proto2MapEnumPlusExtra_IsValidValue] autorelease];
  orig.unknownMapField = [[[GPBInt32EnumDictionary alloc]
      initWithValidationFunction:Proto2MapEnumPlusExtra_IsValidValue] autorelease];
  [orig.knownMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumFoo forKey:0];
  [orig.unknownMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumExtra forKey:0];
  orig.knownBoolMapField = [[[GPBBoolEnumDictionary alloc]
      initWithValidationFunction:Proto2MapEnumPlusExtra_IsValidValue] autorelease];
  orig.unknownBoolMapField = [[[GPBBoolEnumDictionary alloc]
      initWithValidationFunction:Proto2MapEnumPlusExtra_IsValidValue] autorelease];
  [orig.knownBoolMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumFoo forKey:NO];
  [orig.knownBoolMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumBar forKey:YES];
  [orig.unknownBoolMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumBaz forKey:NO];
  [orig.unknownBoolMapField setEnum:Proto2MapEnumPlusExtra_EProto2MapEnumExtra forKey:YES];

  NSData *data = [orig data];
  XCTAssertNotNil(data);
  XCTAssertEqual([orig serializedSize], data.length);
  TestEnumMap *msg1 = [TestEnumMap parseFromData:data error:NULL];
  XCTAssertEqual(msg1.knownMapField.count, 1U);
  int32_t val = -1;
  XCTAssertTrue([msg1.knownMapField getEnum:&val forKey:0]);
  XCTAssertEqual(val, Proto2MapEnum_Proto2MapEnumFoo);
  XCTAssertEqual(msg1.knownBoolMapField.count, 2U);
  val = -1;
  XCTAssertTrue([msg1.knownBoolMapField getEnum:&val forKey:NO]);
  XCTAssertEqual(val, Proto2MapEnum_Proto2MapEnumFoo);
  val = -1;
  XCTAssertTrue([msg1.knownBoolMapField getEnum:&val forKey:YES]);
  XCTAssertEqual(val, Proto2MapEnum_Proto2MapEnumBar);
  XCTAssertEqual(msg1.unknownBoolMapField.count, 1U);
  val = -1;
  XCTAssertTrue([msg1.unknownBoolMapField getEnum:&val forKey:NO]);
  XCTAssertEqual(val, Proto2MapEnum_Proto2MapEnumBaz);
  XCTAssertFalse([msg1.unknownBoolMapField getEnum:&val forKey:YES]);
  GPBUnknownFields *ufs = [[GPBUnknownFields alloc] initFromMessage:msg1];
  XCTAssertEqual(ufs.count, 2U);
  [ufs release];

  data = [msg1 data];
  XCTAssertEqual([msg1 serializedSize], data.length);
  TestEnumMapPlusExtra *msg2 = [TestEnumMapPlusExtra parseFromData:data error:NULL];
  val = -1;
  XCTAssertEqual(msg2.knownMapField.count, 1U);
  XCTAssertTrue([msg2.knownMapField getEnum:&val forKey:0]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumFoo);
  val = -1;
  XCTAssertEqual(msg2.unknownMapField.count, 1U);
  XCTAssertTrue([msg2.unknownMapField getEnum:&val forKey:0]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumExtra);
  XCTAssertEqual(msg2.knownBoolMapField.count, 2U);
  val = -1;
  XCTAssertTrue([msg2.knownBoolMapField getEnum:&val forKey:NO]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumFoo);
  val = -1;
  XCTAssertTrue([msg2.knownBoolMapField getEnum:&val forKey:YES]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumBar);
  XCTAssertEqual(msg2.unknownBoolMapField.count, 2U);
  val = -1;
  XCTAssertTrue([msg2.unknownBoolMapField getEnum:&val forKey:NO]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumBaz);
  val = -1;
  XCTAssertTrue([msg2.unknownBoolMapField getEnum:&val forKey:YES]);
  XCTAssertEqual(val, Proto2MapEnumPlusExtra_EProto2MapEnumExtra);
  ufs = [[GPBUnknownFields alloc] initFromMessage:msg2];
  XCTAssertTrue(ufs.empty);
  [ufs release];

  XCTAssertEqualObjects(orig, msg2);

  [orig release];
}

#pragma mark - Map Round Tripping

- (void)testProto2MapRoundTripping {
  Message2 *msg = [[Message2 alloc] init];

  // Key/Value data should result in different byte lengths on wire to ensure
  // everything is right.
  [msg.mapInt32Int32 setInt32:1000 forKey:200];
  [msg.mapInt32Int32 setInt32:101 forKey:2001];
  [msg.mapInt64Int64 setInt64:1002 forKey:202];
  [msg.mapInt64Int64 setInt64:103 forKey:2003];
  [msg.mapInt64Int64 setInt64:4294967296 forKey:4294967297];
  [msg.mapUint32Uint32 setUInt32:1004 forKey:204];
  [msg.mapUint32Uint32 setUInt32:105 forKey:2005];
  [msg.mapUint64Uint64 setUInt64:1006 forKey:206];
  [msg.mapUint64Uint64 setUInt64:107 forKey:2007];
  [msg.mapUint64Uint64 setUInt64:4294967298 forKey:4294967299];
  [msg.mapSint32Sint32 setInt32:1008 forKey:208];
  [msg.mapSint32Sint32 setInt32:109 forKey:2009];
  [msg.mapSint64Sint64 setInt64:1010 forKey:210];
  [msg.mapSint64Sint64 setInt64:111 forKey:2011];
  [msg.mapSint64Sint64 setInt64:4294967300 forKey:4294967301];
  [msg.mapFixed32Fixed32 setUInt32:1012 forKey:212];
  [msg.mapFixed32Fixed32 setUInt32:113 forKey:2013];
  [msg.mapFixed64Fixed64 setUInt64:1014 forKey:214];
  [msg.mapFixed64Fixed64 setUInt64:115 forKey:2015];
  [msg.mapFixed64Fixed64 setUInt64:4294967302 forKey:4294967303];
  [msg.mapSfixed32Sfixed32 setInt32:1016 forKey:216];
  [msg.mapSfixed32Sfixed32 setInt32:117 forKey:2017];
  [msg.mapSfixed64Sfixed64 setInt64:1018 forKey:218];
  [msg.mapSfixed64Sfixed64 setInt64:119 forKey:2019];
  [msg.mapSfixed64Sfixed64 setInt64:4294967304 forKey:4294967305];
  [msg.mapInt32Float setFloat:1020.f forKey:220];
  [msg.mapInt32Float setFloat:121.f forKey:2021];
  [msg.mapInt32Double setDouble:1022. forKey:222];
  [msg.mapInt32Double setDouble:123. forKey:2023];
  [msg.mapBoolBool setBool:false forKey:true];
  [msg.mapBoolBool setBool:true forKey:false];
  msg.mapStringString[@"224"] = @"1024";
  msg.mapStringString[@"2025"] = @"125";
  msg.mapStringBytes[@"226"] = DataFromCStr("1026");
  msg.mapStringBytes[@"2027"] = DataFromCStr("127");
  Message2 *val1 = [[Message2 alloc] init];
  val1.optionalInt32 = 1028;
  Message2 *val2 = [[Message2 alloc] init];
  val2.optionalInt32 = 129;
  [msg.mapStringMessage setObject:val1 forKey:@"228"];
  [msg.mapStringMessage setObject:val2 forKey:@"2029"];
  [msg.mapInt32Bytes setObject:DataFromCStr("1030 bytes") forKey:230];
  [msg.mapInt32Bytes setObject:DataFromCStr("131") forKey:2031];
  [msg.mapInt32Enum setEnum:Message2_Enum_Bar forKey:232];
  [msg.mapInt32Enum setEnum:Message2_Enum_Baz forKey:2033];
  Message2 *val3 = [[Message2 alloc] init];
  val3.optionalInt32 = 1034;
  Message2 *val4 = [[Message2 alloc] init];
  val4.optionalInt32 = 135;
  [msg.mapInt32Message setObject:val3 forKey:234];
  [msg.mapInt32Message setObject:val4 forKey:2035];
  [msg.mapBoolEnum setEnum:Message2_Enum_Bar forKey:false];
  [msg.mapBoolEnum setEnum:Message2_Enum_Baz forKey:true];

  NSData *data = [msg data];
  XCTAssertNotNil(data);
  Message2 *msg2 = [[Message2 alloc] initWithData:data error:NULL];

  XCTAssertNotEqual(msg2, msg);  // Pointer comparison
  XCTAssertEqualObjects(msg2, msg);

  [val4 release];
  [val3 release];
  [val2 release];
  [val1 release];
  [msg2 release];
  [msg release];
}

- (void)testProto3MapBoolEnumRoundTripping {
  Message3 *msg = [[Message3 alloc] init];
  [msg.mapBoolEnum setEnum:Message3_Enum_Bar forKey:NO];
  // Negative unknown raw enum value exercises 10-byte sign-extended int32 varints.
  [msg.mapBoolEnum setRawValue:-1 forKey:YES];

  NSData *data = [msg data];
  XCTAssertNotNil(data);
  XCTAssertEqual([msg serializedSize], data.length);

  Message3 *msg2 = [[Message3 alloc] initWithData:data error:NULL];
  XCTAssertNotNil(msg2);
  XCTAssertEqualObjects(msg2, msg);

  int32_t val = 0;
  XCTAssertTrue([msg2.mapBoolEnum getEnum:&val forKey:NO]);
  XCTAssertEqual(val, Message3_Enum_Bar);
  XCTAssertTrue([msg2.mapBoolEnum getEnum:&val forKey:YES]);
  XCTAssertEqual(val, Message3_Enum_GPBUnrecognizedEnumeratorValue);
  XCTAssertTrue([msg2.mapBoolEnum getRawValue:&val forKey:YES]);
  XCTAssertEqual(val, -1);

  [msg2 release];
  [msg release];
}

- (void)testHugeFieldNumbersMapRoundTripping {
  {
    TestHugeFieldNumbers *msg = [[TestHugeFieldNumbers alloc] init];
    msg.stringStringMap[@"key"] = @"value";

    NSData *data = [msg data];
    XCTAssertNotNil(data);
    XCTAssertEqual(data.length, [msg serializedSize]);

    NSError *err = nil;
    TestHugeFieldNumbers *msg2 = [TestHugeFieldNumbers parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertEqualObjects(msg2, msg);

    [msg release];
  }

  {
    TestHugeFieldNumberMaps *msg = [[TestHugeFieldNumberMaps alloc] init];
    [msg.mapInt32Int32 setInt32:42 forKey:7];
    [msg.mapStringInt32 setInt32:123 forKey:@"abc"];
    [msg.mapInt32Enum setEnum:TestMapAllTypes_NestedEnum_Bar forKey:9];
    [msg.mapBoolUint64 setUInt64:999ULL forKey:YES];
    [msg.mapBoolInt32 setInt32:-5 forKey:NO];
    [msg.mapBoolBool setBool:YES forKey:NO];
    [msg.mapBoolFloat setFloat:1.5f forKey:YES];
    [msg.mapBoolDouble setDouble:2.5 forKey:NO];
    [msg.mapBoolString setObject:@"val" forKey:YES];
    [msg.mapBoolEnum setEnum:TestMapAllTypes_NestedEnum_Baz forKey:YES];
    [msg.mapInt32String setObject:@"obj" forKey:11];
    msg.mapStringString[@"k"] = @"v";

    NSData *data = [msg data];
    XCTAssertNotNil(data);
    XCTAssertEqual(data.length, [msg serializedSize]);

    NSError *err = nil;
    TestHugeFieldNumberMaps *msg2 = [TestHugeFieldNumberMaps parseFromData:data error:&err];
    XCTAssertNotNil(msg2);
    XCTAssertNil(err);
    XCTAssertEqualObjects(msg2, msg);

    [msg release];
  }
}

- (void)testUnpairedUTF16SurrogateStringsFailSerialization {
  const unichar kLoneHigh[] = {0xD800};
  NSString *bad = [NSString stringWithCharacters:kLoneHigh length:1];

  // Proto2 singular string (with a preceding valid field): -data returns nil, stream writers raise
  // WriteFailed, -delimitedData returns empty data.
  {
    Message2 *msg = [[Message2 alloc] init];
    msg.optionalInt32 = 42;
    msg.optionalString = bad;
    XCTAssertNil([msg data]);
    XCTAssertEqual([msg delimitedData].length, (NSUInteger)0);

    NSMutableData *buf = [NSMutableData dataWithLength:64];
    GPBCodedOutputStream *stream = [GPBCodedOutputStream streamWithData:buf];
    XCTAssertThrowsSpecificNamed([msg writeToCodedOutputStream:stream], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);

    NSMutableData *delimBuf = [NSMutableData dataWithLength:64];
    GPBCodedOutputStream *delimStream = [GPBCodedOutputStream streamWithData:delimBuf];
    XCTAssertThrowsSpecificNamed([msg writeDelimitedToCodedOutputStream:delimStream], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);

    NSOutputStream *outStream = [NSOutputStream outputStreamToMemory];
    [outStream open];
    XCTAssertThrowsSpecificNamed([msg writeToOutputStream:outStream], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
    [outStream close];

    NSOutputStream *delimOutStream = [NSOutputStream outputStreamToMemory];
    [delimOutStream open];
    XCTAssertThrowsSpecificNamed([msg writeDelimitedToOutputStream:delimOutStream], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
    [delimOutStream close];
    [msg release];
  }

  // Proto3 implicit-presence singular, oneof, repeated, nested submessage, and map key/value.
  {
    Message3 *msg = [[Message3 alloc] init];
    msg.optionalString = bad;
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    Message3 *msg = [[Message3 alloc] init];
    msg.oneofString = bad;
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    Message3 *msg = [[Message3 alloc] init];
    [msg.repeatedStringArray addObject:@"ok"];
    [msg.repeatedStringArray addObject:bad];
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    Message3 *outer = [[Message3 alloc] init];
    outer.optionalMessage.optionalString = bad;
    XCTAssertNil([outer data]);
    [outer release];
  }
  {
    Message3 *msg = [[Message3 alloc] init];
    msg.mapStringString[bad] = @"valid";
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    Message3 *msg = [[Message3 alloc] init];
    msg.mapStringString[@"valid"] = bad;
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    TestHugeFieldNumberMaps *msg = [[TestHugeFieldNumberMaps alloc] init];
    [msg.mapInt32String setObject:bad forKey:1];
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
    TestHugeFieldNumberMaps *msg = [[TestHugeFieldNumberMaps alloc] init];
    [msg.mapStringInt32 setInt32:7 forKey:bad];
    XCTAssertNil([msg data]);
    [msg release];
  }
  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    GPBExtensionDescriptor *optStrExt = Objc_Protobuf_Tests_extension_OptionalStringExtension();
    GPBExtensionDescriptor *repStrExt = Objc_Protobuf_Tests_extension_RepeatedStringExtension();
#else
    GPBExtensionDescriptor *optStrExt = [UnittestRoot optionalStringExtension];
    GPBExtensionDescriptor *repStrExt = [UnittestRoot repeatedStringExtension];
#endif
    TestAllExtensions *msg = [[TestAllExtensions alloc] init];
    [msg setExtension:optStrExt value:bad];
    XCTAssertNil([msg data]);
    [msg release];

    TestAllExtensions *repMsg = [[TestAllExtensions alloc] init];
    [repMsg addExtension:repStrExt value:@"ok"];
    [repMsg addExtension:repStrExt value:bad];
    XCTAssertNil([repMsg data]);
    [repMsg release];
  }

  // Valid UTF-16 surrogate pair (U+1F600) still round-trips cleanly.
  {
    const unichar kValidPair[] = {0xD83D, 0xDE00};
    NSString *emoji = [NSString stringWithCharacters:kValidPair length:2];
    Message3 *msg = [[Message3 alloc] init];
    msg.optionalString = emoji;
    NSData *data = [msg data];
    XCTAssertNotNil(data);
    NSError *err = nil;
    Message3 *parsed = [Message3 parseFromData:data error:&err];
    XCTAssertNil(err);
    XCTAssertEqualObjects(parsed.optionalString, emoji);
    [msg release];
  }
}

- (void)testDelimitedData {
  // Empty message.
  TestAllTypes *emptyMsg = [TestAllTypes message];
  // Message with empty autocreated repeated POD and object arrays.
  TestAllTypes *emptyRepeatedMsg = [TestAllTypes message];
  (void)emptyRepeatedMsg.repeatedInt32Array;
  (void)emptyRepeatedMsg.repeatedFixed64Array;
  (void)emptyRepeatedMsg.repeatedBoolArray;
  (void)emptyRepeatedMsg.repeatedStringArray;
  (void)emptyRepeatedMsg.repeatedBytesArray;
  (void)emptyRepeatedMsg.repeatedNestedMessageArray;
  XCTAssertEqual([emptyRepeatedMsg data].length, (NSUInteger)0);

  // Message with empty autocreated packed repeated arrays.
  TestPackedTypes *emptyPackedMsg = [TestPackedTypes message];
  (void)emptyPackedMsg.packedInt32Array;
  (void)emptyPackedMsg.packedFixed64Array;
  (void)emptyPackedMsg.packedEnumArray;
  XCTAssertEqual([emptyPackedMsg data].length, (NSUInteger)0);

  // Populated messages with unpacked and packed repeated fields.
  TestAllTypes *populatedMsg = [TestAllTypes message];
  [self setAllFields:populatedMsg repeatedCount:2];
  TestPackedTypes *populatedPackedMsg = [TestPackedTypes message];
  [self setPackedFields:populatedPackedMsg repeatedCount:3];

  NSArray<GPBMessage *> *messages =
      @[ emptyMsg, emptyRepeatedMsg, emptyPackedMsg, populatedMsg, populatedPackedMsg ];
  for (GPBMessage *msg in messages) {
    NSData *delimited = [msg delimitedData];
    XCTAssertNotNil(delimited);

    NSOutputStream *rawStream = [NSOutputStream outputStreamToMemory];
    [rawStream open];
    [msg writeDelimitedToOutputStream:rawStream];
    [rawStream close];
    NSData *streamData = [rawStream propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(delimited, streamData);

    GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimited];
    NSError *error = nil;
    GPBMessage *parsed = [[msg class] parseDelimitedFromCodedInputStream:input
                                                       extensionRegistry:nil
                                                                   error:&error];
    XCTAssertNil(error);
    XCTAssertEqualObjects(parsed, msg);
  }
}

- (void)testDelimitedDataOverMaximumMessageSize {
  // Reuse a single 1 MiB buffer 2048 times so serializedSize exceeds INT32_MAX (~2 GiB)
  // while using only ~1 MiB of memory.
  NSData *chunk = [NSMutableData dataWithLength:(1024 * 1024)];
  TestAllTypes *msg = [TestAllTypes message];
  for (NSUInteger i = 0; i < 2048; ++i) {
    [msg.repeatedBytesArray addObject:chunk];
  }
  XCTAssertGreaterThan([msg serializedSize], (size_t)INT32_MAX);
  XCTAssertNil([msg data]);
  NSData *delimited = [msg delimitedData];
  XCTAssertNotNil(delimited);
  XCTAssertEqual(delimited.length, (NSUInteger)0);
}

@end
