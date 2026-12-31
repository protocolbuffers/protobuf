// Protocol Buffers - Google's data interchange format
// Copyright 2015 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <XCTest/XCTest.h>

#import "GPBTestUtilities.h"
#import "GPBWellKnownTypes.h"
#import "objectivec/Tests/AnyTest.pbobjc.h"

// Nanosecond time accuracy
static const NSTimeInterval kTimeAccuracy = 1e-9;

@interface WellKnownTypesTest : XCTestCase
@end

@implementation WellKnownTypesTest

- (void)testTimeStamp {
  // Test negative and positive values.
  NSTimeInterval values[] = {
      -428027599.483999967, -1234567.0, -0.5, 0, 0.75, 54321.0, 2468086, 483999967};
  for (size_t i = 0; i < GPBARRAYSIZE(values); ++i) {
    NSTimeInterval value = values[i];

    // Test Creation - date.
    NSDate *date = [NSDate dateWithTimeIntervalSince1970:value];
    GPBTimestamp *timeStamp = [[GPBTimestamp alloc] initWithDate:date];

    XCTAssertGreaterThanOrEqual(timeStamp.nanos, 0, @"Offset %f - Date: %@", (double)value, date);
    XCTAssertLessThan(timeStamp.nanos, 1e9, @"Offset %f - Date: %@", (double)value, date);

    // Comparing timeIntervals instead of directly comparing dates because date
    // equality requires the time intervals to be exactly the same, and the
    // timeintervals go through a bit of floating point error as they are
    // converted back and forth from the internal representation.
    XCTAssertEqualWithAccuracy(value, timeStamp.date.timeIntervalSince1970, kTimeAccuracy,
                               @"Offset %f - Date: %@", (double)value, date);
    [timeStamp release];

    // Test Creation - timeIntervalSince1970.
    timeStamp = [[GPBTimestamp alloc] initWithTimeIntervalSince1970:value];

    XCTAssertGreaterThanOrEqual(timeStamp.nanos, 0, @"Offset %f - Date: %@", (double)value, date);
    XCTAssertLessThan(timeStamp.nanos, 1e9, @"Offset %f - Date: %@", (double)value, date);

    XCTAssertEqualWithAccuracy(value, timeStamp.timeIntervalSince1970, kTimeAccuracy,
                               @"Offset %f - Date: %@", (double)value, date);
    [timeStamp release];

    // Test Mutation - date.
    timeStamp = [[GPBTimestamp alloc] init];
    timeStamp.date = date;

    XCTAssertGreaterThanOrEqual(timeStamp.nanos, 0, @"Offset %f - Date: %@", (double)value, date);
    XCTAssertLessThan(timeStamp.nanos, 1e9, @"Offset %f - Date: %@", (double)value, date);

    XCTAssertEqualWithAccuracy(value, timeStamp.date.timeIntervalSince1970, kTimeAccuracy,
                               @"Offset %f - Date: %@", (double)value, date);
    [timeStamp release];

    // Test Mutation - timeIntervalSince1970.
    timeStamp = [[GPBTimestamp alloc] init];
    timeStamp.timeIntervalSince1970 = value;

    XCTAssertGreaterThanOrEqual(timeStamp.nanos, 0, @"Offset %f - Date: %@", (double)value, date);
    XCTAssertLessThan(timeStamp.nanos, 1e9, @"Offset %f - Date: %@", (double)value, date);

    XCTAssertEqualWithAccuracy(value, timeStamp.date.timeIntervalSince1970, kTimeAccuracy,
                               @"Offset %f - Date: %@", (double)value, date);

    [timeStamp release];
  }
}

- (void)testDuration {
  // Test negative and positive values.
  NSTimeInterval values[] = {-1000.0001, -500.0, -0.5, 0, 0.75, 1000.0, 2000.0002};
  for (size_t i = 0; i < GPBARRAYSIZE(values); ++i) {
    NSTimeInterval value = values[i];

    // Test Creation.
    GPBDuration *duration = [[GPBDuration alloc] initWithTimeInterval:value];
    XCTAssertEqualWithAccuracy(value, duration.timeInterval, kTimeAccuracy, @"For interval %f",
                               (double)value);
    if (value > 0) {
      XCTAssertGreaterThanOrEqual(duration.seconds, 0, @"For interval %f", (double)value);
      XCTAssertGreaterThanOrEqual(duration.nanos, 0, @"For interval %f", (double)value);
    } else {
      XCTAssertLessThanOrEqual(duration.seconds, 0, @"For interval %f", (double)value);
      XCTAssertLessThanOrEqual(duration.nanos, 0, @"For interval %f", (double)value);
    }
    [duration release];

    // Test Mutation.
    duration = [[GPBDuration alloc] init];
    duration.timeInterval = value;
    XCTAssertEqualWithAccuracy(value, duration.timeInterval, kTimeAccuracy, @"For interval %f",
                               (double)value);
    if (value > 0) {
      XCTAssertGreaterThanOrEqual(duration.seconds, 0, @"For interval %f", (double)value);
      XCTAssertGreaterThanOrEqual(duration.nanos, 0, @"For interval %f", (double)value);
    } else {
      XCTAssertLessThanOrEqual(duration.seconds, 0, @"For interval %f", (double)value);
      XCTAssertLessThanOrEqual(duration.nanos, 0, @"For interval %f", (double)value);
    }
    [duration release];
  }
}

- (void)testAnyHelpers {
  // Set and extract covers most of the code.

  AnyTestMessage *subMessage = [AnyTestMessage message];
  subMessage.int32Value = 12345;
  AnyTestMessage *message = [AnyTestMessage message];
  NSError *err = nil;
  message.anyValue = [GPBAny anyWithMessage:subMessage error:&err];
  XCTAssertNil(err);

  NSData *data = message.data;
  XCTAssertNotNil(data);

  AnyTestMessage *message2 = [AnyTestMessage parseFromData:data error:&err];
  XCTAssertNil(err);
  XCTAssertNotNil(message2);
  XCTAssertTrue(message2.hasAnyValue);

  AnyTestMessage *subMessage2 =
      (AnyTestMessage *)[message.anyValue unpackMessageClass:[AnyTestMessage class] error:&err];
  XCTAssertNil(err);
  XCTAssertNotNil(subMessage2);
  XCTAssertEqual(subMessage2.int32Value, 12345);

  // NULL errorPtr in the two calls.

  message.anyValue = [GPBAny anyWithMessage:subMessage error:NULL];
  NSData *data2 = message.data;
  XCTAssertEqualObjects(data2, data);

  AnyTestMessage *subMessage3 =
      (AnyTestMessage *)[message.anyValue unpackMessageClass:[AnyTestMessage class] error:NULL];
  XCTAssertNotNil(subMessage3);
  XCTAssertEqualObjects(subMessage2, subMessage3);

  // Try to extract wrong type.

  GPBTimestamp *wrongMessage =
      (GPBTimestamp *)[message.anyValue unpackMessageClass:[GPBTimestamp class] error:&err];
  XCTAssertNotNil(err);
  XCTAssertNil(wrongMessage);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeTypeURLMismatch);

  wrongMessage = (GPBTimestamp *)[message.anyValue unpackMessageClass:[GPBTimestamp class]
                                                                error:NULL];
  XCTAssertNil(wrongMessage);
}

- (void)testAnyTypeURLPrefixes {
  AnyTestMessage *subMessage = [AnyTestMessage message];
  subMessage.int32Value = 12345;

  struct {
    NSString *prefix;
    NSString *expectedTypeURL;
  } testCases[] = {
      {@"", @"/objc.protobuf.tests.any.TestMessage"},
      {@"/", @"/objc.protobuf.tests.any.TestMessage"},
      {@"type.example.com", @"type.example.com/objc.protobuf.tests.any.TestMessage"},
      {@"type.example.com/", @"type.example.com/objc.protobuf.tests.any.TestMessage"},
  };

  for (size_t i = 0; i < GPBARRAYSIZE(testCases); ++i) {
    NSString *prefix = testCases[i].prefix;
    NSString *expectedTypeURL = testCases[i].expectedTypeURL;

    NSError *err = nil;
    GPBAny *any = [GPBAny anyWithMessage:subMessage typeURLPrefix:prefix error:&err];
    XCTAssertNil(err, @"prefix '%@'", prefix);
    XCTAssertNotNil(any, @"prefix '%@'", prefix);
    XCTAssertEqualObjects(any.typeURL, expectedTypeURL, @"prefix '%@'", prefix);

    AnyTestMessage *unpacked = (AnyTestMessage *)[any unpackMessageClass:[AnyTestMessage class]
                                                                   error:&err];
    XCTAssertNil(err, @"prefix '%@'", prefix);
    XCTAssertEqualObjects(unpacked, subMessage, @"prefix '%@'", prefix);

    GPBAny *packedAny = [GPBAny message];
    XCTAssertTrue([packedAny packWithMessage:subMessage typeURLPrefix:prefix error:&err],
                  @"prefix '%@'", prefix);
    XCTAssertNil(err, @"prefix '%@'", prefix);
    XCTAssertEqualObjects(packedAny.typeURL, expectedTypeURL, @"prefix '%@'", prefix);

    unpacked = (AnyTestMessage *)[packedAny unpackMessageClass:[AnyTestMessage class] error:&err];
    XCTAssertNil(err, @"prefix '%@'", prefix);
    XCTAssertEqualObjects(unpacked, subMessage, @"prefix '%@'", prefix);
  }
}

- (void)testAnyPackSerializationFailure {
  // An unpaired UTF-16 surrogate causes -[GPBMessage data] to fail and return nil in both Debug
  // and Opt builds.
  const unichar kLoneHighSurrogate[] = {0xD800};
  AnyTestMessage *badMessage = [AnyTestMessage message];
  badMessage.text = [NSString stringWithCharacters:kLoneHighSurrogate length:1];
  XCTAssertNil(badMessage.data);

  // Start with a valid packed GPBAny to verify failed packing leaves it untouched.
  AnyTestMessage *goodMessage = [AnyTestMessage message];
  goodMessage.int32Value = 42;
  NSError *err = nil;
  GPBAny *any = [GPBAny anyWithMessage:goodMessage error:&err];
  XCTAssertNil(err);
  XCTAssertNotNil(any);
  NSString *originalTypeURL = [[any.typeURL copy] autorelease];
  NSData *originalValue = [[any.value copy] autorelease];
  XCTAssertGreaterThan(originalTypeURL.length, (NSUInteger)0);
  XCTAssertGreaterThan(originalValue.length, (NSUInteger)0);

  // packWithMessage:error: fails and preserves existing contents.
  XCTAssertFalse([any packWithMessage:badMessage error:&err]);
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);
  XCTAssertEqualObjects(any.typeURL, originalTypeURL);
  XCTAssertEqualObjects(any.value, originalValue);

  // packWithMessage:typeURLPrefix:error: fails and preserves existing contents.
  err = nil;
  XCTAssertFalse([any packWithMessage:badMessage typeURLPrefix:@"type.example.com/" error:&err]);
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);
  XCTAssertEqualObjects(any.typeURL, originalTypeURL);
  XCTAssertEqualObjects(any.value, originalValue);

  // NULL errorPtr is handled safely and preserves existing contents.
  XCTAssertFalse([any packWithMessage:badMessage error:NULL]);
  XCTAssertFalse([any packWithMessage:badMessage typeURLPrefix:@"type.example.com/" error:NULL]);
  XCTAssertEqualObjects(any.typeURL, originalTypeURL);
  XCTAssertEqualObjects(any.value, originalValue);

  // anyWithMessage:error: and anyWithMessage:typeURLPrefix:error: return nil with error.
  err = nil;
  XCTAssertNil([GPBAny anyWithMessage:badMessage error:&err]);
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);

  err = nil;
  XCTAssertNil([GPBAny anyWithMessage:badMessage typeURLPrefix:@"type.example.com/" error:&err]);
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);

  XCTAssertNil([GPBAny anyWithMessage:badMessage error:NULL]);
  XCTAssertNil([GPBAny anyWithMessage:badMessage typeURLPrefix:@"type.example.com/" error:NULL]);

  // initWithMessage:error: and initWithMessage:typeURLPrefix:error: return nil with error.
  err = nil;
  GPBAny *initAny = [[GPBAny alloc] initWithMessage:badMessage error:&err];
  XCTAssertNil(initAny);
  [initAny release];
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);

  err = nil;
  initAny = [[GPBAny alloc] initWithMessage:badMessage
                              typeURLPrefix:@"type.example.com/"
                                      error:&err];
  XCTAssertNil(initAny);
  [initAny release];
  XCTAssertNotNil(err);
  XCTAssertEqualObjects(err.domain, GPBWellKnownTypesErrorDomain);
  XCTAssertEqual(err.code, GPBWellKnownTypesErrorCodeFailedToSerializeMessage);

  initAny = [[GPBAny alloc] initWithMessage:badMessage error:NULL];
  XCTAssertNil(initAny);
  [initAny release];

  initAny = [[GPBAny alloc] initWithMessage:badMessage
                              typeURLPrefix:@"type.example.com/"
                                      error:NULL];
  XCTAssertNil(initAny);
  [initAny release];

  // A valid empty message produces non-nil zero-length data and must still pack cleanly.
  AnyTestMessage *emptyMessage = [AnyTestMessage message];
  XCTAssertNotNil(emptyMessage.data);
  XCTAssertEqual(emptyMessage.data.length, (NSUInteger)0);
  err = nil;
  GPBAny *emptyAny = [GPBAny anyWithMessage:emptyMessage error:&err];
  XCTAssertNil(err);
  XCTAssertNotNil(emptyAny);
  XCTAssertEqualObjects(emptyAny.typeURL,
                        @"type.googleapis.com/objc.protobuf.tests.any.TestMessage");
  XCTAssertEqual(emptyAny.value.length, (NSUInteger)0);
}

@end
