// Protocol Buffers - Google's data interchange format
// Copyright 2015 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <objc/runtime.h>

#import "GPBMessage.h"
#import "GPBTestUtilities.h"
#import "objectivec/Tests/MapUnittest.pbobjc.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestMapAllTypes.pbobjc.h"
#import "objectivec/Tests/UnittestPreserveUnknownEnum.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto2.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto3.pbobjc.h"

@interface GPBMergeKVOTestObserver : NSObject
@end

@implementation GPBMergeKVOTestObserver

- (void)observeValueForKeyPath:(__unused NSString *)keyPath
                      ofObject:(__unused id)object
                        change:(__unused NSDictionary *)change
                       context:(__unused void *)context {
}

@end

@interface MessageMergeTests : GPBTestCase
@end

@implementation MessageMergeTests

// TODO: Pull tests over from GPBMessageTests that are merge specific.

- (void)testProto3MergingAndZeroValues {
  // Proto2 covered in other tests.

  Message3 *src = [[Message3 alloc] init];
  Message3 *dst = [[Message3 alloc] init];
  NSData *testData1 = [@"abc" dataUsingEncoding:NSUTF8StringEncoding];
  NSData *testData2 = [@"def" dataUsingEncoding:NSUTF8StringEncoding];

  dst.optionalInt32 = 1;
  dst.optionalInt64 = 1;
  dst.optionalUint32 = 1;
  dst.optionalUint64 = 1;
  dst.optionalSint32 = 1;
  dst.optionalSint64 = 1;
  dst.optionalFixed32 = 1;
  dst.optionalFixed64 = 1;
  dst.optionalSfixed32 = 1;
  dst.optionalSfixed64 = 1;
  dst.optionalFloat = 1.0f;
  dst.optionalDouble = 1.0;
  dst.optionalBool = YES;
  dst.optionalString = @"bar";
  dst.optionalBytes = testData1;
  dst.optionalEnum = Message3_Enum_Bar;

  // All zeros, nothing should overright.

  src.optionalInt32 = 0;
  src.optionalInt64 = 0;
  src.optionalUint32 = 0;
  src.optionalUint64 = 0;
  src.optionalSint32 = 0;
  src.optionalSint64 = 0;
  src.optionalFixed32 = 0;
  src.optionalFixed64 = 0;
  src.optionalSfixed32 = 0;
  src.optionalSfixed64 = 0;
  src.optionalFloat = 0.0f;
  src.optionalDouble = 0.0;
  src.optionalBool = NO;
  src.optionalString = @"";
  src.optionalBytes = [NSData data];
  src.optionalEnum = Message3_Enum_Foo;  // first value

  [dst mergeFrom:src];

  XCTAssertEqual(dst.optionalInt32, 1);
  XCTAssertEqual(dst.optionalInt64, 1);
  XCTAssertEqual(dst.optionalUint32, 1U);
  XCTAssertEqual(dst.optionalUint64, 1U);
  XCTAssertEqual(dst.optionalSint32, 1);
  XCTAssertEqual(dst.optionalSint64, 1);
  XCTAssertEqual(dst.optionalFixed32, 1U);
  XCTAssertEqual(dst.optionalFixed64, 1U);
  XCTAssertEqual(dst.optionalSfixed32, 1);
  XCTAssertEqual(dst.optionalSfixed64, 1);
  XCTAssertEqual(dst.optionalFloat, 1.0f);
  XCTAssertEqual(dst.optionalDouble, 1.0);
  XCTAssertEqual(dst.optionalBool, YES);
  XCTAssertEqualObjects(dst.optionalString, @"bar");
  XCTAssertEqualObjects(dst.optionalBytes, testData1);
  XCTAssertEqual(dst.optionalEnum, Message3_Enum_Bar);

  // Half the values that will replace.

  src.optionalInt32 = 0;
  src.optionalInt64 = 2;
  src.optionalUint32 = 0;
  src.optionalUint64 = 2;
  src.optionalSint32 = 0;
  src.optionalSint64 = 2;
  src.optionalFixed32 = 0;
  src.optionalFixed64 = 2;
  src.optionalSfixed32 = 0;
  src.optionalSfixed64 = 2;
  src.optionalFloat = 0.0f;
  src.optionalDouble = 2.0;
  src.optionalBool = YES;  // No other value to use.  :(
  src.optionalString = @"baz";
  src.optionalBytes = nil;
  src.optionalEnum = Message3_Enum_Baz;

  [dst mergeFrom:src];

  XCTAssertEqual(dst.optionalInt32, 1);
  XCTAssertEqual(dst.optionalInt64, 2);
  XCTAssertEqual(dst.optionalUint32, 1U);
  XCTAssertEqual(dst.optionalUint64, 2U);
  XCTAssertEqual(dst.optionalSint32, 1);
  XCTAssertEqual(dst.optionalSint64, 2);
  XCTAssertEqual(dst.optionalFixed32, 1U);
  XCTAssertEqual(dst.optionalFixed64, 2U);
  XCTAssertEqual(dst.optionalSfixed32, 1);
  XCTAssertEqual(dst.optionalSfixed64, 2);
  XCTAssertEqual(dst.optionalFloat, 1.0f);
  XCTAssertEqual(dst.optionalDouble, 2.0);
  XCTAssertEqual(dst.optionalBool, YES);
  XCTAssertEqualObjects(dst.optionalString, @"baz");
  XCTAssertEqualObjects(dst.optionalBytes, testData1);
  XCTAssertEqual(dst.optionalEnum, Message3_Enum_Baz);

  // Other half the values that will replace.

  src.optionalInt32 = 3;
  src.optionalInt64 = 0;
  src.optionalUint32 = 3;
  src.optionalUint64 = 0;
  src.optionalSint32 = 3;
  src.optionalSint64 = 0;
  src.optionalFixed32 = 3;
  src.optionalFixed64 = 0;
  src.optionalSfixed32 = 3;
  src.optionalSfixed64 = 0;
  src.optionalFloat = 3.0f;
  src.optionalDouble = 0.0;
  src.optionalBool = YES;  // No other value to use.  :(
  src.optionalString = nil;
  src.optionalBytes = testData2;
  src.optionalEnum = Message3_Enum_Foo;

  [dst mergeFrom:src];

  XCTAssertEqual(dst.optionalInt32, 3);
  XCTAssertEqual(dst.optionalInt64, 2);
  XCTAssertEqual(dst.optionalUint32, 3U);
  XCTAssertEqual(dst.optionalUint64, 2U);
  XCTAssertEqual(dst.optionalSint32, 3);
  XCTAssertEqual(dst.optionalSint64, 2);
  XCTAssertEqual(dst.optionalFixed32, 3U);
  XCTAssertEqual(dst.optionalFixed64, 2U);
  XCTAssertEqual(dst.optionalSfixed32, 3);
  XCTAssertEqual(dst.optionalSfixed64, 2);
  XCTAssertEqual(dst.optionalFloat, 3.0f);
  XCTAssertEqual(dst.optionalDouble, 2.0);
  XCTAssertEqual(dst.optionalBool, YES);
  XCTAssertEqualObjects(dst.optionalString, @"baz");
  XCTAssertEqualObjects(dst.optionalBytes, testData2);
  XCTAssertEqual(dst.optionalEnum, Message3_Enum_Baz);

  [src release];
  [dst release];
}

- (void)testProto3MergingEnums {
  UnknownEnumsMyMessage *src = [UnknownEnumsMyMessage message];
  UnknownEnumsMyMessage *dst = [UnknownEnumsMyMessage message];

  // Known value.

  src.e = UnknownEnumsMyEnum_Bar;
  src.repeatedEArray = [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnum_IsValidValue
                                                        rawValue:UnknownEnumsMyEnum_Bar];
  src.repeatedPackedEArray =
      [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnum_IsValidValue
                                       rawValue:UnknownEnumsMyEnum_Bar];
  src.oneofE1 = UnknownEnumsMyEnum_Bar;

  [dst mergeFrom:src];

  XCTAssertEqual(dst.e, UnknownEnumsMyEnum_Bar);
  XCTAssertEqual(dst.repeatedEArray.count, 1U);
  XCTAssertEqual([dst.repeatedEArray valueAtIndex:0], UnknownEnumsMyEnum_Bar);
  XCTAssertEqual(dst.repeatedPackedEArray.count, 1U);
  XCTAssertEqual([dst.repeatedPackedEArray valueAtIndex:0], UnknownEnumsMyEnum_Bar);
  XCTAssertEqual(dst.oneofE1, UnknownEnumsMyEnum_Bar);

  // Unknown value.

  const int32_t kUnknownValue = 666;

  SetUnknownEnumsMyMessage_E_RawValue(src, kUnknownValue);
  src.repeatedEArray = [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnum_IsValidValue
                                                        rawValue:kUnknownValue];
  src.repeatedPackedEArray =
      [GPBEnumArray arrayWithValidationFunction:UnknownEnumsMyEnum_IsValidValue
                                       rawValue:kUnknownValue];
  SetUnknownEnumsMyMessage_OneofE1_RawValue(src, kUnknownValue);

  [dst mergeFrom:src];

  XCTAssertEqual(dst.e, UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual(UnknownEnumsMyMessage_E_RawValue(dst), kUnknownValue);
  XCTAssertEqual(dst.repeatedEArray.count, 2U);
  XCTAssertEqual([dst.repeatedEArray valueAtIndex:0], UnknownEnumsMyEnum_Bar);
  XCTAssertEqual([dst.repeatedEArray valueAtIndex:1],
                 UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual([dst.repeatedEArray rawValueAtIndex:1], kUnknownValue);
  XCTAssertEqual(dst.repeatedPackedEArray.count, 2U);
  XCTAssertEqual([dst.repeatedPackedEArray valueAtIndex:0], UnknownEnumsMyEnum_Bar);
  XCTAssertEqual([dst.repeatedPackedEArray valueAtIndex:1],
                 UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual([dst.repeatedPackedEArray rawValueAtIndex:1], kUnknownValue);
  XCTAssertEqual(dst.oneofE1, UnknownEnumsMyEnum_GPBUnrecognizedEnumeratorValue);
  XCTAssertEqual(UnknownEnumsMyMessage_OneofE1_RawValue(dst), kUnknownValue);
}

- (void)testProto2MergeOneof {
  Message2 *src = [Message2 message];
  Message2 *dst = [Message2 message];

  //
  // Make sure whatever is in dst gets cleared out be merging in something else.
  //

  dst.oneofEnum = Message2_Enum_Bar;

  // @@protoc_objc_autogen: Tests/GPBMessageTests+Merge.m:merge2_tests
  // This block of code is generated, do not edit it directly.

  src.oneofInt32 = 10;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofInt32);
  XCTAssertEqual(dst.oneofInt32, 10);
  XCTAssertEqual(dst.oneofEnum, Message2_Enum_Baz);

  src.oneofInt64 = 11;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofInt64);
  XCTAssertEqual(dst.oneofInt64, 11);
  XCTAssertEqual(dst.oneofInt32, 100);

  src.oneofUint32 = 12U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofUint32);
  XCTAssertEqual(dst.oneofUint32, 12U);
  XCTAssertEqual(dst.oneofInt64, 101);

  src.oneofUint64 = 13U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofUint64);
  XCTAssertEqual(dst.oneofUint64, 13U);
  XCTAssertEqual(dst.oneofUint32, 102U);

  src.oneofSint32 = 14;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofSint32);
  XCTAssertEqual(dst.oneofSint32, 14);
  XCTAssertEqual(dst.oneofUint64, 103U);

  src.oneofSint64 = 15;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofSint64);
  XCTAssertEqual(dst.oneofSint64, 15);
  XCTAssertEqual(dst.oneofSint32, 104);

  src.oneofFixed32 = 16U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofFixed32);
  XCTAssertEqual(dst.oneofFixed32, 16U);
  XCTAssertEqual(dst.oneofSint64, 105);

  src.oneofFixed64 = 17U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofFixed64);
  XCTAssertEqual(dst.oneofFixed64, 17U);
  XCTAssertEqual(dst.oneofFixed32, 106U);

  src.oneofSfixed32 = 18;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofSfixed32);
  XCTAssertEqual(dst.oneofSfixed32, 18);
  XCTAssertEqual(dst.oneofFixed64, 107U);

  src.oneofSfixed64 = 19;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofSfixed64);
  XCTAssertEqual(dst.oneofSfixed64, 19);
  XCTAssertEqual(dst.oneofSfixed32, 108);

  src.oneofFloat = 20.0f;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofFloat);
  XCTAssertEqual(dst.oneofFloat, 20.0f);
  XCTAssertEqual(dst.oneofSfixed64, 109);

  src.oneofDouble = 21.0;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofDouble);
  XCTAssertEqual(dst.oneofDouble, 21.0);
  XCTAssertEqual(dst.oneofFloat, 110.0f);

  src.oneofBool = NO;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofBool);
  XCTAssertEqual(dst.oneofBool, NO);
  XCTAssertEqual(dst.oneofDouble, 111.0);

  src.oneofEnum = Message2_Enum_Bar;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofEnum);
  XCTAssertEqual(dst.oneofEnum, Message2_Enum_Bar);
  XCTAssertEqual(dst.oneofBool, YES);
  // @@protoc_objc_autogen_end

  NSString *oneofStringDefault = @"string";
  NSData *oneofBytesDefault = [@"data" dataUsingEncoding:NSUTF8StringEncoding];

  src.oneofString = @"foo";
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofString);
  XCTAssertEqualObjects(dst.oneofString, @"foo");
  XCTAssertEqual(dst.oneofEnum, Message2_Enum_Baz);

  src.oneofBytes = [@"bar" dataUsingEncoding:NSUTF8StringEncoding];
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofBytes);
  XCTAssertEqualObjects(dst.oneofBytes, [@"bar" dataUsingEncoding:NSUTF8StringEncoding]);
  XCTAssertEqualObjects(dst.oneofString, oneofStringDefault);

  Message2_OneofGroup *group = [Message2_OneofGroup message];
  group.a = 666;
  src.oneofGroup = group;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofGroup);
  Message2_OneofGroup *mergedGroup = [[dst.oneofGroup retain] autorelease];
  XCTAssertNotNil(mergedGroup);
  XCTAssertNotEqual(mergedGroup, group);  // Pointer comparison.
  XCTAssertEqualObjects(mergedGroup, group);
  XCTAssertEqualObjects(dst.oneofBytes, oneofBytesDefault);

  Message2 *subMessage = [Message2 message];
  subMessage.optionalInt32 = 777;
  src.oneofMessage = subMessage;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofMessage);
  Message2 *mergedSubMessage = [[dst.oneofMessage retain] autorelease];
  XCTAssertNotNil(mergedSubMessage);
  XCTAssertNotEqual(mergedSubMessage, subMessage);  // Pointer comparison.
  XCTAssertEqualObjects(mergedSubMessage, subMessage);
  XCTAssertNotNil(dst.oneofGroup);
  XCTAssertNotEqual(dst.oneofGroup, mergedGroup);  // Pointer comparison.

  // Back to something else to make sure message clears out ok.

  src.oneofInt32 = 10;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofInt32);
  XCTAssertNotNil(dst.oneofMessage);
  XCTAssertNotEqual(dst.oneofMessage,
                    mergedSubMessage);  // Pointer comparison.

  //
  // Test merging in to message/group when they already had something.
  //

  src.oneofGroup = group;
  mergedGroup = [Message2_OneofGroup message];
  mergedGroup.b = 888;
  dst.oneofGroup = mergedGroup;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofGroup);
  // Shouldn't have been a new object.
  XCTAssertEqual(dst.oneofGroup, mergedGroup);  // Pointer comparison.
  XCTAssertEqual(dst.oneofGroup.a, 666);        // Pointer comparison.
  XCTAssertEqual(dst.oneofGroup.b, 888);        // Pointer comparison.

  src.oneofMessage = subMessage;
  mergedSubMessage = [Message2 message];
  mergedSubMessage.optionalInt64 = 999;
  dst.oneofMessage = mergedSubMessage;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message2_O_OneOfCase_OneofMessage);
  // Shouldn't have been a new object.
  XCTAssertEqual(dst.oneofMessage, mergedSubMessage);   // Pointer comparison.
  XCTAssertEqual(dst.oneofMessage.optionalInt32, 777);  // Pointer comparison.
  XCTAssertEqual(dst.oneofMessage.optionalInt64, 999);  // Pointer comparison.
}

- (void)testProto3MergeOneof {
  Message3 *src = [Message3 message];
  Message3 *dst = [Message3 message];

  //
  // Make sure whatever is in dst gets cleared out be merging in something else.
  //

  dst.oneofEnum = Message3_Enum_Bar;

  // @@protoc_objc_autogen: Tests/GPBMessageTests+Merge.m:merge3_tests
  // This block of code is generated, do not edit it directly.

  src.oneofInt32 = 10;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofInt32);
  XCTAssertEqual(dst.oneofInt32, 10);
  XCTAssertEqual(dst.oneofEnum, Message3_Enum_Foo);

  src.oneofInt64 = 11;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofInt64);
  XCTAssertEqual(dst.oneofInt64, 11);
  XCTAssertEqual(dst.oneofInt32, 0);

  src.oneofUint32 = 12U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofUint32);
  XCTAssertEqual(dst.oneofUint32, 12U);
  XCTAssertEqual(dst.oneofInt64, 0);

  src.oneofUint64 = 13U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofUint64);
  XCTAssertEqual(dst.oneofUint64, 13U);
  XCTAssertEqual(dst.oneofUint32, 0U);

  src.oneofSint32 = 14;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofSint32);
  XCTAssertEqual(dst.oneofSint32, 14);
  XCTAssertEqual(dst.oneofUint64, 0U);

  src.oneofSint64 = 15;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofSint64);
  XCTAssertEqual(dst.oneofSint64, 15);
  XCTAssertEqual(dst.oneofSint32, 0);

  src.oneofFixed32 = 16U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofFixed32);
  XCTAssertEqual(dst.oneofFixed32, 16U);
  XCTAssertEqual(dst.oneofSint64, 0);

  src.oneofFixed64 = 17U;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofFixed64);
  XCTAssertEqual(dst.oneofFixed64, 17U);
  XCTAssertEqual(dst.oneofFixed32, 0U);

  src.oneofSfixed32 = 18;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofSfixed32);
  XCTAssertEqual(dst.oneofSfixed32, 18);
  XCTAssertEqual(dst.oneofFixed64, 0U);

  src.oneofSfixed64 = 19;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofSfixed64);
  XCTAssertEqual(dst.oneofSfixed64, 19);
  XCTAssertEqual(dst.oneofSfixed32, 0);

  src.oneofFloat = 20.0f;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofFloat);
  XCTAssertEqual(dst.oneofFloat, 20.0f);
  XCTAssertEqual(dst.oneofSfixed64, 0);

  src.oneofDouble = 21.0;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofDouble);
  XCTAssertEqual(dst.oneofDouble, 21.0);
  XCTAssertEqual(dst.oneofFloat, 0.0f);

  src.oneofBool = YES;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofBool);
  XCTAssertEqual(dst.oneofBool, YES);
  XCTAssertEqual(dst.oneofDouble, 0.0);

  src.oneofEnum = Message3_Enum_Bar;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofEnum);
  XCTAssertEqual(dst.oneofEnum, Message3_Enum_Bar);
  XCTAssertEqual(dst.oneofBool, NO);
  // @@protoc_objc_autogen_end

  NSString *oneofStringDefault = @"";
  NSData *oneofBytesDefault = [NSData data];

  src.oneofString = @"foo";
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofString);
  XCTAssertEqualObjects(dst.oneofString, @"foo");
  XCTAssertEqual(dst.oneofEnum, Message3_Enum_Foo);

  src.oneofBytes = [@"bar" dataUsingEncoding:NSUTF8StringEncoding];
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofBytes);
  XCTAssertEqualObjects(dst.oneofBytes, [@"bar" dataUsingEncoding:NSUTF8StringEncoding]);
  XCTAssertEqualObjects(dst.oneofString, oneofStringDefault);

  Message3 *subMessage = [Message3 message];
  subMessage.optionalInt32 = 777;
  src.oneofMessage = subMessage;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofMessage);
  Message3 *mergedSubMessage = [[dst.oneofMessage retain] autorelease];
  XCTAssertNotNil(mergedSubMessage);
  XCTAssertNotEqual(mergedSubMessage, subMessage);  // Pointer comparison.
  XCTAssertEqualObjects(mergedSubMessage, subMessage);
  XCTAssertEqualObjects(dst.oneofBytes, oneofBytesDefault);

  // Back to something else to make sure message clears out ok.

  src.oneofInt32 = 10;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofInt32);
  XCTAssertNotNil(dst.oneofMessage);
  XCTAssertNotEqual(dst.oneofMessage,
                    mergedSubMessage);  // Pointer comparison.

  //
  // Test merging in to message when they already had something.
  //

  src.oneofMessage = subMessage;
  mergedSubMessage = [Message3 message];
  mergedSubMessage.optionalInt64 = 999;
  dst.oneofMessage = mergedSubMessage;
  [dst mergeFrom:src];
  XCTAssertEqual(dst.oOneOfCase, Message3_O_OneOfCase_OneofMessage);
  // Shouldn't have been a new object.
  XCTAssertEqual(dst.oneofMessage, mergedSubMessage);   // Pointer comparison.
  XCTAssertEqual(dst.oneofMessage.optionalInt32, 777);  // Pointer comparison.
  XCTAssertEqual(dst.oneofMessage.optionalInt64, 999);  // Pointer comparison.
}

#pragma mark - Subset from from map_tests.cc

// TEST(GeneratedMapFieldTest, CopyFromMessageMap)
- (void)testMap_CopyFromMessageMap {
  TestMessageMap *msg1 = [[TestMessageMap alloc] init];
  TestMessageMap *msg2 = [[TestMessageMap alloc] init];

  TestAllTypes *subMsg = [TestAllTypes message];
  subMsg.repeatedInt32Array = [GPBInt32Array arrayWithValue:100];
  [msg1.mapInt32Message setObject:subMsg forKey:0];
  subMsg = nil;

  subMsg = [TestAllTypes message];
  subMsg.repeatedInt32Array = [GPBInt32Array arrayWithValue:101];

  [msg2.mapInt32Message setObject:subMsg forKey:0];
  subMsg = nil;

  [msg1 mergeFrom:msg2];

  // Checks repeated field is overwritten and deep-copied.
  XCTAssertEqual(msg1.mapInt32Message.count, 1U);
  subMsg = [msg1.mapInt32Message objectForKey:0];
  XCTAssertNotNil(subMsg);
  XCTAssertNotEqual(subMsg, [msg2.mapInt32Message objectForKey:0]);  // Pointer comparison.
  XCTAssertEqual(subMsg.repeatedInt32Array.count, 1U);
  XCTAssertEqual([subMsg.repeatedInt32Array valueAtIndex:0], 101);

  [msg2 release];
  [msg1 release];
}

- (void)testMergeFromSelf_EmptyAndAutocreatedThrows {
  TestAllTypes *msg = [[TestAllTypes alloc] init];
  XCTAssertThrowsSpecificNamed([msg mergeFrom:msg], NSException, NSInvalidArgumentException);
  TestAllTypes_NestedMessage *autocreated = msg.optionalNestedMessage;
  XCTAssertThrowsSpecificNamed([autocreated mergeFrom:autocreated], NSException,
                               NSInvalidArgumentException);
  XCTAssertFalse(msg.hasOptionalNestedMessage);
  [msg release];
}

- (void)testMergeFromSelf_PopulatedThrowsAndCopySucceeds {
  TestAllTypes *msg = [[TestAllTypes alloc] init];
  msg.optionalInt32 = 42;
  [msg.repeatedInt32Array addValue:7];
  msg.optionalNestedMessage.bb = 99;

  XCTAssertThrowsSpecificNamed([msg mergeFrom:msg], NSException, NSInvalidArgumentException);
  XCTAssertEqual(msg.optionalInt32, 42);
  XCTAssertEqual(msg.repeatedInt32Array.count, (NSUInteger)1);
  XCTAssertEqual([msg.repeatedInt32Array valueAtIndex:0], 7);
  XCTAssertEqual(msg.optionalNestedMessage.bb, 99);

  // Merging a copy works as expected.
  TestAllTypes *copy = [msg copy];
  XCTAssertNoThrow([msg mergeFrom:copy]);
  XCTAssertEqual(msg.repeatedInt32Array.count, (NSUInteger)2);
  [copy release];
  [msg release];
}

- (void)testMergeFromSelf_SharedNestedSubmessageThrows {
  TestAllTypes *dst = [[TestAllTypes alloc] init];
  TestAllTypes *src = [[TestAllTypes alloc] init];
  TestAllTypes_NestedMessage *shared = [[TestAllTypes_NestedMessage alloc] init];
  shared.bb = 12;
  dst.optionalNestedMessage = shared;
  src.optionalNestedMessage = shared;

  XCTAssertThrowsSpecificNamed([dst mergeFrom:src], NSException, NSInvalidArgumentException);

  [shared release];
  [src release];
  [dst release];
}

- (void)testMergeFrom_MismatchedClassAndNilThrow {
  TestAllTypes *msg = [[TestAllTypes alloc] init];
  ForeignMessage *other = [[ForeignMessage alloc] init];
  XCTAssertThrowsSpecificNamed([msg mergeFrom:(id)other], NSException, NSInvalidArgumentException);
  GPBMessage *nilMsg = nil;
  XCTAssertThrowsSpecificNamed([msg mergeFrom:nilMsg], NSException, NSInvalidArgumentException);
  NSObject *nonMessage = [[NSObject alloc] init];
  @try {
    [msg mergeFrom:(id)nonMessage];
    XCTFail(@"Expected NSInvalidArgumentException");
  } @catch (NSException *exception) {
    XCTAssertEqualObjects(exception.name, NSInvalidArgumentException);
    XCTAssertTrue([exception.reason hasPrefix:@"Classes must match"]);
  }
  [nonMessage release];
  [other release];
  [msg release];
}

- (void)testMergeFrom_BaseGPBMessageAndConcreteSubclassThrow {
  TestAllTypes *concrete = [[TestAllTypes alloc] init];
  concrete.optionalInt32 = 42;
  GPBMessage *bare = [[GPBMessage alloc] init];

  // Concrete merging from bare GPBMessage must throw without reading past bare's 0-byte storage.
  XCTAssertThrowsSpecificNamed([concrete mergeFrom:bare], NSException, NSInvalidArgumentException);
  XCTAssertEqual(concrete.optionalInt32, 42);

  // Autocreated concrete submessage must remain invisible when mergeFrom: throws.
  TestAllTypes_NestedMessage *autocreated = concrete.optionalNestedMessage;
  XCTAssertThrowsSpecificNamed([autocreated mergeFrom:bare], NSException,
                               NSInvalidArgumentException);
  XCTAssertFalse(concrete.hasOptionalNestedMessage);

  // Bare GPBMessage merging from concrete subclass (with or without extensions) must throw
  // without mutating bare's unknown fields or extension map.
  XCTAssertThrowsSpecificNamed([bare mergeFrom:concrete], NSException, NSInvalidArgumentException);
  TestAllExtensions *extMsg = [self allExtensionsSetRepeatedCount:1];
  XCTAssertThrowsSpecificNamed([bare mergeFrom:extMsg], NSException, NSInvalidArgumentException);
  XCTAssertEqual(bare.serializedSize, 0U);
  XCTAssertEqual(bare.data.length, 0U);

  [bare release];
  [concrete release];
}

- (void)testMergeFrom_BaseGPBMessageToBaseGPBMessage {
  TestAllTypes *seed = [[TestAllTypes alloc] init];
  seed.optionalInt32 = 123;
  NSData *wireData = [seed data];
  XCTAssertGreaterThan(wireData.length, 0U);

  NSError *error = nil;
  GPBMessage *bareSrc = [[GPBMessage alloc] initWithData:wireData error:&error];
  XCTAssertNotNil(bareSrc);
  XCTAssertNil(error);

  GPBMessage *bareDst = [[GPBMessage alloc] init];
  XCTAssertNoThrow([bareDst mergeFrom:bareSrc]);
  XCTAssertEqualObjects([bareDst data], wireData);

  // Self-merge on a bare GPBMessage still throws.
  XCTAssertThrowsSpecificNamed([bareDst mergeFrom:bareDst], NSException,
                               NSInvalidArgumentException);

  [bareDst release];
  [bareSrc release];
  [seed release];
}

- (void)testMergeFrom_KVOObservedMessage {
  GPBMergeKVOTestObserver *observer = [[GPBMergeKVOTestObserver alloc] init];
  TestAllTypes *observed = [[TestAllTypes alloc] init];
  [observed addObserver:observer forKeyPath:@"optionalInt32" options:0 context:NULL];

  TestAllTypes *plain = [[TestAllTypes alloc] init];
  plain.optionalInt32 = 77;
  XCTAssertNoThrow([observed mergeFrom:plain]);
  XCTAssertEqual(observed.optionalInt32, 77);

  TestAllTypes *dst = [[TestAllTypes alloc] init];
  XCTAssertNoThrow([dst mergeFrom:observed]);
  XCTAssertEqual(dst.optionalInt32, 77);

  GPBMessage *bare = [[GPBMessage alloc] init];
  XCTAssertThrowsSpecificNamed([observed mergeFrom:bare], NSException, NSInvalidArgumentException);
  XCTAssertThrowsSpecificNamed([bare mergeFrom:observed], NSException, NSInvalidArgumentException);

  [observed removeObserver:observer forKeyPath:@"optionalInt32"];
  [bare release];
  [dst release];
  [plain release];
  [observed release];
  [observer release];
}

- (void)testMergeFrom_RepeatedSubmessagesAreDeepCopied {
  Message2 *src = [[Message2 alloc] init];
  Message2 *srcItem = [Message2 message];
  srcItem.optionalInt32 = 10;
  srcItem.optionalMessage.optionalInt32 = 20;
  [src.repeatedMessageArray addObject:srcItem];

  // Merge into empty destination.
  Message2 *dstEmpty = [[Message2 alloc] init];
  [dstEmpty mergeFrom:src];
  XCTAssertEqual(dstEmpty.repeatedMessageArray.count, 1U);
  Message2 *copiedFromEmpty = dstEmpty.repeatedMessageArray[0];
  XCTAssertNotEqual(copiedFromEmpty, srcItem);  // Pointer comparison.
  XCTAssertNotEqual(copiedFromEmpty.optionalMessage, srcItem.optionalMessage);
  XCTAssertEqualObjects(copiedFromEmpty, srcItem);

  // Merge into destination with an existing element and verify independence.
  Message2 *dstPopulated = [[Message2 alloc] init];
  Message2 *existingItem = [Message2 message];
  existingItem.optionalInt32 = 5;
  [dstPopulated.repeatedMessageArray addObject:existingItem];
  [dstPopulated mergeFrom:src];
  XCTAssertEqual(dstPopulated.repeatedMessageArray.count, 2U);
  XCTAssertEqual(dstPopulated.repeatedMessageArray[0], existingItem);  // Preserved in place.
  Message2 *copiedIntoPopulated = dstPopulated.repeatedMessageArray[1];
  XCTAssertNotEqual(copiedIntoPopulated, srcItem);
  XCTAssertEqualObjects(copiedIntoPopulated, srcItem);

  // Merge into a destination with a pre-fetched autocreated array.
  Message2 *dstAuto = [[Message2 alloc] init];
  NSMutableArray *autoArray = dstAuto.repeatedMessageArray;
  [dstAuto mergeFrom:src];
  XCTAssertEqual(dstAuto.repeatedMessageArray, autoArray);
  XCTAssertEqual(autoArray.count, 1U);
  XCTAssertNotEqual(autoArray[0], srcItem);

  // Mutating src after merge must not affect any destination.
  srcItem.optionalInt32 = 999;
  srcItem.optionalMessage.optionalInt32 = 888;
  XCTAssertEqual(copiedFromEmpty.optionalInt32, 10);
  XCTAssertEqual(copiedFromEmpty.optionalMessage.optionalInt32, 20);
  XCTAssertEqual(copiedIntoPopulated.optionalInt32, 10);
  XCTAssertEqual(copiedIntoPopulated.optionalMessage.optionalInt32, 20);
  XCTAssertEqual([(Message2 *)autoArray[0] optionalInt32], 10);

  [dstAuto release];
  [dstPopulated release];
  [dstEmpty release];
  [src release];
}

- (void)testMergeFrom_RepeatedGroupsAreDeepCopied {
  Message2 *src = [[Message2 alloc] init];
  Message2_RepeatedGroup *srcGroup = [Message2_RepeatedGroup message];
  srcGroup.a = 42;
  [src.repeatedGroupArray addObject:srcGroup];

  Message2 *dst = [[Message2 alloc] init];
  [dst mergeFrom:src];
  XCTAssertEqual(dst.repeatedGroupArray.count, 1U);
  Message2_RepeatedGroup *dstGroup = dst.repeatedGroupArray[0];
  XCTAssertNotEqual(dstGroup, srcGroup);  // Pointer comparison.
  XCTAssertEqualObjects(dstGroup, srcGroup);

  srcGroup.a = 999;
  XCTAssertEqual(dstGroup.a, 42);

  [dst release];
  [src release];
}

- (void)testMergeFrom_StringKeyedMessageMapIsDeepCopied {
  Message2 *src = [[Message2 alloc] init];
  Message2 *srcA = [Message2 message];
  srcA.optionalInt32 = 11;
  srcA.optionalMessage.optionalInt32 = 111;
  Message2 *srcB = [Message2 message];
  srcB.optionalInt32 = 22;
  src.mapStringMessage[@"a"] = srcA;
  src.mapStringMessage[@"b"] = srcB;

  // Merge into empty destination.
  Message2 *dstEmpty = [[Message2 alloc] init];
  [dstEmpty mergeFrom:src];
  XCTAssertEqual(dstEmpty.mapStringMessage.count, 2U);
  Message2 *emptyA = dstEmpty.mapStringMessage[@"a"];
  XCTAssertNotEqual(emptyA, srcA);  // Pointer comparison.
  XCTAssertNotEqual(emptyA.optionalMessage, srcA.optionalMessage);
  XCTAssertEqualObjects(emptyA, srcA);

  // Merge into non-empty destination (one untouched key, one overwritten key, one new key).
  Message2 *dstPopulated = [[Message2 alloc] init];
  Message2 *dstKeep = [Message2 message];
  dstKeep.optionalInt32 = 1;
  Message2 *dstOldA = [Message2 message];
  dstOldA.optionalInt32 = 2;
  dstOldA.optionalInt64 = 3;
  dstPopulated.mapStringMessage[@"keep"] = dstKeep;
  dstPopulated.mapStringMessage[@"a"] = dstOldA;
  [dstPopulated mergeFrom:src];
  XCTAssertEqual(dstPopulated.mapStringMessage.count, 3U);
  XCTAssertEqual(dstPopulated.mapStringMessage[@"keep"], dstKeep);
  Message2 *popA = dstPopulated.mapStringMessage[@"a"];
  XCTAssertNotEqual(popA, srcA);
  XCTAssertNotEqual(popA, dstOldA);
  XCTAssertEqual(popA.optionalInt32, 11);
  XCTAssertFalse(popA.hasOptionalInt64);  // Map entry replaces, does not merge.
  XCTAssertNotEqual(dstPopulated.mapStringMessage[@"b"], srcB);

  // Merge into pre-fetched autocreated dictionary.
  Message2 *dstAuto = [[Message2 alloc] init];
  NSMutableDictionary *autoDict = dstAuto.mapStringMessage;
  [dstAuto mergeFrom:src];
  XCTAssertEqual(dstAuto.mapStringMessage, autoDict);
  XCTAssertEqual(autoDict.count, 2U);
  XCTAssertNotEqual(autoDict[@"a"], srcA);

  // Mutating src must not affect any destination.
  srcA.optionalInt32 = 999;
  srcA.optionalMessage.optionalInt32 = 888;
  XCTAssertEqual(emptyA.optionalInt32, 11);
  XCTAssertEqual(emptyA.optionalMessage.optionalInt32, 111);
  XCTAssertEqual(popA.optionalInt32, 11);
  XCTAssertEqual([(Message2 *)autoDict[@"a"] optionalInt32], 11);

  [dstAuto release];
  [dstPopulated release];
  [dstEmpty release];
  [src release];
}

- (void)testMergeFrom_TypedMessageMapsAreDeepCopied {
  TestMapAllTypes *src = [[TestMapAllTypes alloc] init];
  TestMapAllTypes_NestedMessage *srcInt32 = [TestMapAllTypes_NestedMessage message];
  srcInt32.a = 1;
  [src.mapInt32Message setObject:srcInt32 forKey:10];

  TestMapAllTypes_NestedMessage *srcUint32 = [TestMapAllTypes_NestedMessage message];
  srcUint32.a = 2;
  [src.mapUint32Message setObject:srcUint32 forKey:20U];

  TestMapAllTypes_NestedMessage *srcInt64 = [TestMapAllTypes_NestedMessage message];
  srcInt64.a = 3;
  [src.mapInt64Message setObject:srcInt64 forKey:30LL];

  TestMapAllTypes_NestedMessage *srcUint64 = [TestMapAllTypes_NestedMessage message];
  srcUint64.a = 4;
  [src.mapUint64Message setObject:srcUint64 forKey:40ULL];

  TestMapAllTypes_NestedMessage *srcBool = [TestMapAllTypes_NestedMessage message];
  srcBool.a = 5;
  [src.mapBoolMessage setObject:srcBool forKey:YES];

  // Merge into empty destination (exercises nil existing map path).
  TestMapAllTypes *dstEmpty = [[TestMapAllTypes alloc] init];
  [dstEmpty mergeFrom:src];
  TestMapAllTypes_NestedMessage *emptyInt32 = [dstEmpty.mapInt32Message objectForKey:10];
  TestMapAllTypes_NestedMessage *emptyUint32 = [dstEmpty.mapUint32Message objectForKey:20U];
  TestMapAllTypes_NestedMessage *emptyInt64 = [dstEmpty.mapInt64Message objectForKey:30LL];
  TestMapAllTypes_NestedMessage *emptyUint64 = [dstEmpty.mapUint64Message objectForKey:40ULL];
  TestMapAllTypes_NestedMessage *emptyBool = [dstEmpty.mapBoolMessage objectForKey:YES];
  XCTAssertNotEqual(emptyInt32, srcInt32);
  XCTAssertNotEqual(emptyUint32, srcUint32);
  XCTAssertNotEqual(emptyInt64, srcInt64);
  XCTAssertNotEqual(emptyUint64, srcUint64);
  XCTAssertNotEqual(emptyBool, srcBool);
  XCTAssertEqualObjects(dstEmpty, src);

  // Merge into populated destination (existing keys preserved, colliding keys replaced across all
  // 5 typed object dictionaries).
  TestMapAllTypes *dstPopulated = [[TestMapAllTypes alloc] init];
  TestMapAllTypes_NestedMessage *keepInt32 = [TestMapAllTypes_NestedMessage message];
  keepInt32.a = 100;
  [dstPopulated.mapInt32Message setObject:keepInt32 forKey:11];
  TestMapAllTypes_NestedMessage *oldInt32 = [TestMapAllTypes_NestedMessage message];
  oldInt32.a = 101;
  [dstPopulated.mapInt32Message setObject:oldInt32 forKey:10];

  TestMapAllTypes_NestedMessage *keepUint32 = [TestMapAllTypes_NestedMessage message];
  keepUint32.a = 102;
  [dstPopulated.mapUint32Message setObject:keepUint32 forKey:21U];
  TestMapAllTypes_NestedMessage *oldUint32 = [TestMapAllTypes_NestedMessage message];
  oldUint32.a = 103;
  [dstPopulated.mapUint32Message setObject:oldUint32 forKey:20U];

  TestMapAllTypes_NestedMessage *keepInt64 = [TestMapAllTypes_NestedMessage message];
  keepInt64.a = 104;
  [dstPopulated.mapInt64Message setObject:keepInt64 forKey:31LL];
  TestMapAllTypes_NestedMessage *oldInt64 = [TestMapAllTypes_NestedMessage message];
  oldInt64.a = 105;
  [dstPopulated.mapInt64Message setObject:oldInt64 forKey:30LL];

  TestMapAllTypes_NestedMessage *keepUint64 = [TestMapAllTypes_NestedMessage message];
  keepUint64.a = 106;
  [dstPopulated.mapUint64Message setObject:keepUint64 forKey:41ULL];
  TestMapAllTypes_NestedMessage *oldUint64 = [TestMapAllTypes_NestedMessage message];
  oldUint64.a = 107;
  [dstPopulated.mapUint64Message setObject:oldUint64 forKey:40ULL];

  TestMapAllTypes_NestedMessage *keepBool = [TestMapAllTypes_NestedMessage message];
  keepBool.a = 200;
  [dstPopulated.mapBoolMessage setObject:keepBool forKey:NO];

  [dstPopulated mergeFrom:src];
  XCTAssertEqual([dstPopulated.mapInt32Message objectForKey:11], keepInt32);
  TestMapAllTypes_NestedMessage *popInt32 = [dstPopulated.mapInt32Message objectForKey:10];
  XCTAssertNotEqual(popInt32, srcInt32);
  XCTAssertNotEqual(popInt32, oldInt32);
  XCTAssertEqual(popInt32.a, 1);

  XCTAssertEqual([dstPopulated.mapUint32Message objectForKey:21U], keepUint32);
  TestMapAllTypes_NestedMessage *popUint32 = [dstPopulated.mapUint32Message objectForKey:20U];
  XCTAssertNotEqual(popUint32, srcUint32);
  XCTAssertNotEqual(popUint32, oldUint32);
  XCTAssertEqual(popUint32.a, 2);

  XCTAssertEqual([dstPopulated.mapInt64Message objectForKey:31LL], keepInt64);
  TestMapAllTypes_NestedMessage *popInt64 = [dstPopulated.mapInt64Message objectForKey:30LL];
  XCTAssertNotEqual(popInt64, srcInt64);
  XCTAssertNotEqual(popInt64, oldInt64);
  XCTAssertEqual(popInt64.a, 3);

  XCTAssertEqual([dstPopulated.mapUint64Message objectForKey:41ULL], keepUint64);
  TestMapAllTypes_NestedMessage *popUint64 = [dstPopulated.mapUint64Message objectForKey:40ULL];
  XCTAssertNotEqual(popUint64, srcUint64);
  XCTAssertNotEqual(popUint64, oldUint64);
  XCTAssertEqual(popUint64.a, 4);

  XCTAssertEqual([dstPopulated.mapBoolMessage objectForKey:NO], keepBool);
  TestMapAllTypes_NestedMessage *popBool = [dstPopulated.mapBoolMessage objectForKey:YES];
  XCTAssertNotEqual(popBool, srcBool);
  XCTAssertEqual(popBool.a, 5);

  // Mutating src values must not affect any destination.
  srcInt32.a = 999;
  srcUint32.a = 999;
  srcInt64.a = 999;
  srcUint64.a = 999;
  srcBool.a = 999;
  XCTAssertEqual(emptyInt32.a, 1);
  XCTAssertEqual(emptyUint32.a, 2);
  XCTAssertEqual(emptyInt64.a, 3);
  XCTAssertEqual(emptyUint64.a, 4);
  XCTAssertEqual(emptyBool.a, 5);
  XCTAssertEqual(popInt32.a, 1);
  XCTAssertEqual(popUint32.a, 2);
  XCTAssertEqual(popInt64.a, 3);
  XCTAssertEqual(popUint64.a, 4);
  XCTAssertEqual(popBool.a, 5);

  [dstPopulated release];
  [dstEmpty release];
  [src release];
}

- (void)testMergeFrom_AutocreatedTypedMessageMapPreservesIdentityAndDeepCopies {
  TestMapAllTypes *src = [[TestMapAllTypes alloc] init];
  TestMapAllTypes_NestedMessage *srcInt32 = [TestMapAllTypes_NestedMessage message];
  srcInt32.a = 7;
  [src.mapInt32Message setObject:srcInt32 forKey:1];
  TestMapAllTypes_NestedMessage *srcBool = [TestMapAllTypes_NestedMessage message];
  srcBool.a = 8;
  [src.mapBoolMessage setObject:srcBool forKey:YES];

  TestMapAllTypes *dst = [[TestMapAllTypes alloc] init];
  GPBInt32ObjectDictionary *autoInt32Map = dst.mapInt32Message;
  GPBBoolObjectDictionary *autoBoolMap = dst.mapBoolMessage;

  [dst mergeFrom:src];
  XCTAssertEqual(dst.mapInt32Message, autoInt32Map);
  XCTAssertEqual(dst.mapBoolMessage, autoBoolMap);
  TestMapAllTypes_NestedMessage *dstInt32 = [autoInt32Map objectForKey:1];
  TestMapAllTypes_NestedMessage *dstBool = [autoBoolMap objectForKey:YES];
  XCTAssertNotEqual(dstInt32, srcInt32);
  XCTAssertNotEqual(dstBool, srcBool);

  srcInt32.a = 999;
  srcBool.a = 999;
  XCTAssertEqual(dstInt32.a, 7);
  XCTAssertEqual(dstBool.a, 8);

  [dst release];
  [src release];
}

- (void)testMergeFrom_EmptyAutocreatedContainersInSource {
  // Touch getters on src to create empty autocreated containers.
  Message2 *srcMsg = [[Message2 alloc] init];
  XCTAssertEqual(srcMsg.repeatedMessageArray.count, 0U);
  XCTAssertEqual(srcMsg.mapStringMessage.count, 0U);
  XCTAssertEqual(srcMsg.mapInt32Message.count, 0U);

  Message2 *dstEmpty = [[Message2 alloc] init];
  [dstEmpty mergeFrom:srcMsg];
  XCTAssertEqual(dstEmpty.repeatedMessageArray_Count, 0U);
  XCTAssertEqual(dstEmpty.mapStringMessage_Count, 0U);
  XCTAssertEqual(dstEmpty.mapInt32Message_Count, 0U);

  Message2 *dstAuto = [[Message2 alloc] init];
  NSMutableArray *autoArray = dstAuto.repeatedMessageArray;
  NSMutableDictionary *autoStringMap = dstAuto.mapStringMessage;
  GPBInt32ObjectDictionary *autoInt32Map = dstAuto.mapInt32Message;
  [dstAuto mergeFrom:srcMsg];
  XCTAssertEqual(dstAuto.repeatedMessageArray, autoArray);
  XCTAssertEqual(dstAuto.mapStringMessage, autoStringMap);
  XCTAssertEqual(dstAuto.mapInt32Message, autoInt32Map);
  XCTAssertEqual(autoArray.count, 0U);
  XCTAssertEqual(autoStringMap.count, 0U);
  XCTAssertEqual(autoInt32Map.count, 0U);

  Message2 *dstPopulated = [[Message2 alloc] init];
  Message2 *existingRepeated = [Message2 message];
  existingRepeated.optionalInt32 = 77;
  Message2 *existingStringVal = [Message2 message];
  existingStringVal.optionalInt32 = 78;
  Message2 *existingInt32Val = [Message2 message];
  existingInt32Val.optionalInt32 = 79;
  [dstPopulated.repeatedMessageArray addObject:existingRepeated];
  dstPopulated.mapStringMessage[@"k"] = existingStringVal;
  [dstPopulated.mapInt32Message setObject:existingInt32Val forKey:1];
  [dstPopulated mergeFrom:srcMsg];
  XCTAssertEqual(dstPopulated.repeatedMessageArray.count, 1U);
  XCTAssertEqual(dstPopulated.repeatedMessageArray[0], existingRepeated);
  XCTAssertEqual(dstPopulated.mapStringMessage[@"k"], existingStringVal);
  XCTAssertEqual([dstPopulated.mapInt32Message objectForKey:1], existingInt32Val);

  TestMapAllTypes *srcMap = [[TestMapAllTypes alloc] init];
  XCTAssertEqual(srcMap.mapBoolMessage.count, 0U);
  TestMapAllTypes *dstMapAuto = [[TestMapAllTypes alloc] init];
  GPBBoolObjectDictionary *autoBoolMap = dstMapAuto.mapBoolMessage;
  [dstMapAuto mergeFrom:srcMap];
  XCTAssertEqual(dstMapAuto.mapBoolMessage, autoBoolMap);
  XCTAssertEqual(autoBoolMap.count, 0U);

  [dstMapAuto release];
  [srcMap release];
  [dstPopulated release];
  [dstAuto release];
  [dstEmpty release];
  [srcMsg release];
}

- (void)testMergeFrom_DetachesAutocreatedExtensionsWhenExtensionMapIsNil {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *nestedExt =
      Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension();
  GPBExtensionDescriptor *foreignExt =
      Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension();
  GPBExtensionDescriptor *groupExt = Objc_Protobuf_Tests_extension_OptionalGroupExtension();
  GPBExtensionDescriptor *int32Ext = Objc_Protobuf_Tests_extension_OptionalInt32Extension();
#else
  GPBExtensionDescriptor *nestedExt = [UnittestRoot optionalNestedMessageExtension];
  GPBExtensionDescriptor *foreignExt = [UnittestRoot optionalForeignMessageExtension];
  GPBExtensionDescriptor *groupExt = [UnittestRoot optionalGroupExtension];
  GPBExtensionDescriptor *int32Ext = [UnittestRoot optionalInt32Extension];
#endif

  TestAllExtensions *dst = [[TestAllExtensions alloc] init];
  // Fetch unset singular message/group extensions while dst->extensionMap_ is nil.
  // Leave the autocreated group extension unretained so autocreatedExtensionMap_ is
  // its sole owner during detachment.
  TestAllTypes_NestedMessage *autoNested = [[dst getExtension:nestedExt] retain];
  ForeignMessage *autoForeign = [[dst getExtension:foreignExt] retain];
  (void)[dst getExtension:groupExt];
  XCTAssertFalse([dst hasExtension:nestedExt]);
  XCTAssertFalse([dst hasExtension:foreignExt]);
  XCTAssertFalse([dst hasExtension:groupExt]);

  TestAllExtensions *src = [[TestAllExtensions alloc] init];
  TestAllTypes_NestedMessage *srcNested = [TestAllTypes_NestedMessage message];
  srcNested.bb = 42;
  [src setExtension:nestedExt value:srcNested];
  OptionalGroup_extension *srcGroup = [OptionalGroup_extension message];
  srcGroup.a = 77;
  [src setExtension:groupExt value:srcGroup];
  [src setExtension:int32Ext value:@7];

  [dst mergeFrom:src];

  XCTAssertTrue([dst hasExtension:nestedExt]);
  XCTAssertTrue([dst hasExtension:groupExt]);
  XCTAssertEqual(((OptionalGroup_extension *)[dst getExtension:groupExt]).a, 77);
  XCTAssertEqualObjects([dst getExtension:int32Ext], @7);
  TestAllTypes_NestedMessage *mergedNested = [dst getExtension:nestedExt];
  XCTAssertNotEqual(mergedNested, autoNested);  // Pointer comparison.
  XCTAssertEqual(mergedNested.bb, 42);
  XCTAssertFalse([dst hasExtension:foreignExt]);

  // Mutating the detached autocreated handle must not overwrite the merged extension.
  autoNested.bb = 999;
  XCTAssertEqual(autoNested.bb, 999);
  XCTAssertEqual([dst getExtension:nestedExt], mergedNested);
  XCTAssertEqual(((TestAllTypes_NestedMessage *)[dst getExtension:nestedExt]).bb, 42);

  // An unrelated autocreated extension not present in src must remain attached.
  autoForeign.c = 123;
  XCTAssertTrue([dst hasExtension:foreignExt]);
  XCTAssertEqual([dst getExtension:foreignExt], autoForeign);
  XCTAssertEqual(((ForeignMessage *)[dst getExtension:foreignExt]).c, 123);

  [autoForeign release];
  [autoNested release];
  [src release];
  [dst release];
}

- (void)testMergeFrom_DetachesAutocreatedExtensionsWhenExtensionMapIsNonNil {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *nestedExt =
      Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension();
  GPBExtensionDescriptor *foreignExt =
      Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension();
  GPBExtensionDescriptor *int32Ext = Objc_Protobuf_Tests_extension_OptionalInt32Extension();
#else
  GPBExtensionDescriptor *nestedExt = [UnittestRoot optionalNestedMessageExtension];
  GPBExtensionDescriptor *foreignExt = [UnittestRoot optionalForeignMessageExtension];
  GPBExtensionDescriptor *int32Ext = [UnittestRoot optionalInt32Extension];
#endif

  TestAllExtensions *dst = [[TestAllExtensions alloc] init];
  [dst setExtension:int32Ext value:@1];
  TestAllTypes_NestedMessage *autoNested = [[dst getExtension:nestedExt] retain];
  ForeignMessage *autoForeign = [[dst getExtension:foreignExt] retain];
  XCTAssertFalse([dst hasExtension:nestedExt]);
  XCTAssertFalse([dst hasExtension:foreignExt]);

  TestAllExtensions *src = [[TestAllExtensions alloc] init];
  TestAllTypes_NestedMessage *srcNested = [TestAllTypes_NestedMessage message];
  srcNested.bb = 55;
  [src setExtension:nestedExt value:srcNested];

  [dst mergeFrom:src];

  TestAllTypes_NestedMessage *mergedNested = [dst getExtension:nestedExt];
  XCTAssertNotEqual(mergedNested, autoNested);  // Pointer comparison.
  XCTAssertEqual(mergedNested.bb, 55);

  // Mutating the detached autocreated handle must not overwrite the merged extension.
  autoNested.bb = 888;
  XCTAssertEqual(autoNested.bb, 888);
  XCTAssertEqual([dst getExtension:nestedExt], mergedNested);
  XCTAssertEqual(((TestAllTypes_NestedMessage *)[dst getExtension:nestedExt]).bb, 55);

  // An unrelated autocreated extension not present in src must remain attached.
  autoForeign.c = 456;
  XCTAssertTrue([dst hasExtension:foreignExt]);
  XCTAssertEqual([dst getExtension:foreignExt], autoForeign);
  XCTAssertEqual(((ForeignMessage *)[dst getExtension:foreignExt]).c, 456);

  [autoForeign release];
  [autoNested release];
  [src release];
  [dst release];
}

@end
