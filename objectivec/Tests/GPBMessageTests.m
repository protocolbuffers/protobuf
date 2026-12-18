// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <objc/runtime.h>

#import "GPBArray.h"
#import "GPBArray_PackagePrivate.h"
#import "GPBDescriptor.h"
#import "GPBDictionary.h"
#import "GPBDictionary_PackagePrivate.h"
#import "GPBMessage.h"
#import "GPBMessage_PackagePrivate.h"
#import "GPBTestUtilities.h"
#import "GPBUnknownField.h"
#import "GPBUnknownField_PackagePrivate.h"
#import "GPBUnknownFields.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestImport.pbobjc.h"
#import "objectivec/Tests/UnittestObjc.pbobjc.h"
#import "objectivec/Tests/UnittestObjcOptions.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto2.pbobjc.h"

// Helper class to test KVO.
@interface GPBKVOTestObserver : NSObject {
  id observee_;
  NSString *keyPath_;
}

@property(nonatomic) BOOL didObserve;
- (id)initWithObservee:(id)observee keyPath:(NSString *)keyPath;
@end

@implementation GPBKVOTestObserver

@synthesize didObserve;

- (id)initWithObservee:(id)observee keyPath:(NSString *)keyPath {
  if (self = [super init]) {
    observee_ = [observee retain];
    keyPath_ = [keyPath copy];
    [observee_ addObserver:self forKeyPath:keyPath_ options:0 context:NULL];
  }
  return self;
}

- (void)dealloc {
  [observee_ removeObserver:self forKeyPath:keyPath_];
  [observee_ release];
  [keyPath_ release];
  [super dealloc];
}

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(__unused id)object
                        change:(__unused NSDictionary *)change
                       context:(__unused void *)context {
  if ([keyPath isEqualToString:keyPath_]) {
    self.didObserve = YES;
  }
}

@end

// Helper to observe synchronous deallocation of an object under MRC.
@interface GPBTestDeallocWatcher : NSObject {
  BOOL *deallocated_;
}
- (instancetype)initWithFlag:(BOOL *)deallocated;
@end

@implementation GPBTestDeallocWatcher

- (instancetype)initWithFlag:(BOOL *)deallocated {
  if ((self = [super init])) {
    deallocated_ = deallocated;
  }
  return self;
}

- (void)dealloc {
  *deallocated_ = YES;
  [super dealloc];
}

@end

// Minimal NSCoder returning arbitrary values (or failing) for kGPBDataCoderKey ("GPBData").
@interface GPBTestCorruptArchiveCoder : NSCoder {
  id value_;
  NSError *recordedError_;
  BOOL throwOnFail_;
  BOOL throwOnDecode_;
  BOOL failOnDecode_;
}
@property(nonatomic, readonly, retain) NSError *recordedError;
- (instancetype)initWithValue:(id)value
                  throwOnFail:(BOOL)throwOnFail
                throwOnDecode:(BOOL)throwOnDecode
                 failOnDecode:(BOOL)failOnDecode;
@end

@implementation GPBTestCorruptArchiveCoder

@synthesize recordedError = recordedError_;

- (instancetype)initWithValue:(id)value
                  throwOnFail:(BOOL)throwOnFail
                throwOnDecode:(BOOL)throwOnDecode
                 failOnDecode:(BOOL)failOnDecode {
  if ((self = [super init])) {
    value_ = [value retain];
    throwOnFail_ = throwOnFail;
    throwOnDecode_ = throwOnDecode;
    failOnDecode_ = failOnDecode;
  }
  return self;
}

- (void)dealloc {
  [value_ release];
  [recordedError_ release];
  [super dealloc];
}

- (BOOL)allowsKeyedCoding {
  return YES;
}

- (id)decodeObjectOfClass:(Class)aClass forKey:(NSString *)key {
  if (throwOnDecode_) {
    [NSException raise:NSInvalidUnarchiveOperationException format:@"Simulated decode failure"];
  }
  if (failOnDecode_) {
    [self failWithError:[NSError errorWithDomain:NSCocoaErrorDomain
                                            code:NSCoderReadCorruptError
                                        userInfo:nil]];
    return nil;
  }
  if ([key isEqualToString:@"GPBData"] && aClass == [NSData class]) {
    return value_;
  }
  return nil;
}

- (NSError *)error {
  return recordedError_;
}

- (void)failWithError:(NSError *)error {
  if (recordedError_ != error) {
    [recordedError_ release];
    recordedError_ = [error retain];
  }
  if (throwOnFail_) {
    [NSException raise:NSInvalidUnarchiveOperationException format:@"%@", error];
  }
}

@end

// Helper to build a real NSKeyedArchiver payload with an arbitrary object under "GPBData".
@interface GPBTestCorruptArchiveEncoder : NSObject <NSSecureCoding> {
  id value_;
}
- (instancetype)initWithValue:(id)value;
@end

@implementation GPBTestCorruptArchiveEncoder

+ (BOOL)supportsSecureCoding {
  return YES;
}

- (instancetype)initWithValue:(id)value {
  if ((self = [super init])) {
    value_ = [value retain];
  }
  return self;
}

- (instancetype)initWithCoder:(__unused NSCoder *)aDecoder {
  return [super init];
}

- (void)encodeWithCoder:(NSCoder *)aCoder {
  [aCoder encodeObject:value_ forKey:@"GPBData"];
}

- (void)dealloc {
  [value_ release];
  [super dealloc];
}

@end

@interface MessageTests : GPBTestCase
@end

@implementation MessageTests

// TODO: this should get split into a few files of logic junks, it is
// a jumble of things at the moment (and the testutils have a bunch of the real
// assertions).

- (TestAllTypes *)mergeSource {
  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt32:1];
  [message setOptionalString:@"foo"];
  [message setOptionalForeignMessage:[ForeignMessage message]];
  [message.repeatedStringArray addObject:@"bar"];
  return message;
}

- (TestAllTypes *)mergeDestination {
  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt64:2];
  [message setOptionalString:@"baz"];
  ForeignMessage *foreignMessage = [ForeignMessage message];
  [foreignMessage setC:3];
  [message setOptionalForeignMessage:foreignMessage];
  [message.repeatedStringArray addObject:@"qux"];
  return message;
}

- (TestAllTypes *)mergeDestinationWithoutForeignMessageIvar {
  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt64:2];
  [message setOptionalString:@"baz"];
  [message.repeatedStringArray addObject:@"qux"];
  return message;
}

- (TestAllTypes *)mergeResult {
  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt32:1];
  [message setOptionalInt64:2];
  [message setOptionalString:@"foo"];
  ForeignMessage *foreignMessage = [ForeignMessage message];
  [foreignMessage setC:3];
  [message setOptionalForeignMessage:foreignMessage];
  [message.repeatedStringArray addObject:@"qux"];
  [message.repeatedStringArray addObject:@"bar"];
  return message;
}

- (TestAllTypes *)mergeResultForDestinationWithoutForeignMessageIvar {
  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt32:1];
  [message setOptionalInt64:2];
  [message setOptionalString:@"foo"];
  ForeignMessage *foreignMessage = [ForeignMessage message];
  [message setOptionalForeignMessage:foreignMessage];
  [message.repeatedStringArray addObject:@"qux"];
  [message.repeatedStringArray addObject:@"bar"];
  return message;
}

- (TestAllExtensions *)mergeExtensionsDestination {
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@5];
#else
  [message setExtension:[UnittestRoot optionalInt32Extension] value:@5];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalStringExtension() value:@"foo"];
#else
  [message setExtension:[UnittestRoot optionalStringExtension] value:@"foo"];
#endif
  ForeignMessage *foreignMessage = [ForeignMessage message];
  foreignMessage.c = 4;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()
                  value:foreignMessage];
#else
  [message setExtension:[UnittestRoot optionalForeignMessageExtension] value:foreignMessage];
#endif
  TestAllTypes_NestedMessage *nestedMessage = [TestAllTypes_NestedMessage message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()
                  value:nestedMessage];
#else
  [message setExtension:[UnittestRoot optionalNestedMessageExtension] value:nestedMessage];
#endif
  return message;
}

- (TestAllExtensions *)mergeExtensionsSource {
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt64Extension() value:@6];
#else
  [message setExtension:[UnittestRoot optionalInt64Extension] value:@6];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalStringExtension() value:@"bar"];
#else
  [message setExtension:[UnittestRoot optionalStringExtension] value:@"bar"];
#endif
  ForeignMessage *foreignMessage = [ForeignMessage message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()
                  value:foreignMessage];
#else
  [message setExtension:[UnittestRoot optionalForeignMessageExtension] value:foreignMessage];
#endif
  TestAllTypes_NestedMessage *nestedMessage = [TestAllTypes_NestedMessage message];
  nestedMessage.bb = 7;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()
                  value:nestedMessage];
#else
  [message setExtension:[UnittestRoot optionalNestedMessageExtension] value:nestedMessage];
#endif
  return message;
}

- (TestAllExtensions *)mergeExtensionsResult {
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@5];
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt64Extension() value:@6];
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalStringExtension() value:@"bar"];
#else
  [message setExtension:[UnittestRoot optionalInt32Extension] value:@5];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt64Extension() value:@6];
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalStringExtension() value:@"bar"];
#else
  [message setExtension:[UnittestRoot optionalInt64Extension] value:@6];
  [message setExtension:[UnittestRoot optionalStringExtension] value:@"bar"];
#endif
#endif
  ForeignMessage *foreignMessage = [ForeignMessage message];
  foreignMessage.c = 4;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()
                  value:foreignMessage];
#else
  [message setExtension:[UnittestRoot optionalForeignMessageExtension] value:foreignMessage];
#endif
  TestAllTypes_NestedMessage *nestedMessage = [TestAllTypes_NestedMessage message];
  nestedMessage.bb = 7;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()
                  value:nestedMessage];
#else
  [message setExtension:[UnittestRoot optionalNestedMessageExtension] value:nestedMessage];
#endif
  return message;
}

- (void)testMergeFrom {
  TestAllTypes *result = [[self.mergeDestination copy] autorelease];
  [result mergeFrom:self.mergeSource];
  NSData *resultData = [result data];
  NSData *mergeResultData = [self.mergeResult data];
  XCTAssertEqualObjects(resultData, mergeResultData);
  XCTAssertEqualObjects(result, self.mergeResult);

  // Test when destination does not have an Ivar (type is an object) but source
  // has such Ivar.
  // The result must has the Ivar which is same as the one in source.
  result = [[self.mergeDestinationWithoutForeignMessageIvar copy] autorelease];
  [result mergeFrom:self.mergeSource];
  resultData = [result data];
  mergeResultData = [self.mergeResultForDestinationWithoutForeignMessageIvar data];
  XCTAssertEqualObjects(resultData, mergeResultData);
  XCTAssertEqualObjects(result, self.mergeResultForDestinationWithoutForeignMessageIvar);

  // Test when destination is empty.
  // The result must is same as the source.
  result = [TestAllTypes message];
  [result mergeFrom:self.mergeSource];
  resultData = [result data];
  mergeResultData = [self.mergeSource data];
  XCTAssertEqualObjects(resultData, mergeResultData);
  XCTAssertEqualObjects(result, self.mergeSource);
}

- (void)testMergeFromWithExtensions {
  TestAllExtensions *result = [self mergeExtensionsDestination];
  [result mergeFrom:[self mergeExtensionsSource]];
  NSData *resultData = [result data];
  NSData *mergeResultData = [[self mergeExtensionsResult] data];
  XCTAssertEqualObjects(resultData, mergeResultData);
  XCTAssertEqualObjects(result, [self mergeExtensionsResult]);

  // Test merging from data.
  result = [self mergeExtensionsDestination];
  NSData *data = [[self mergeExtensionsSource] data];
  XCTAssertNotNil(data);
  NSError *error = nil;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([result mergeFromData:data
                    extensionRegistry:Objc_Protobuf_Tests_UnittestRoot_Registry()
                                error:&error]);
#else
  XCTAssertTrue([result mergeFromData:data
                    extensionRegistry:[UnittestRoot extensionRegistry]
                                error:&error]);
#endif
  XCTAssertNil(error);
  resultData = [result data];
  XCTAssertEqualObjects(resultData, mergeResultData);
  XCTAssertEqualObjects(result, [self mergeExtensionsResult]);
}

- (void)testIsEquals {
  TestAllTypes *result = [[self.mergeDestination copy] autorelease];
  [result mergeFrom:self.mergeSource];
  XCTAssertEqualObjects(result.data, self.mergeResult.data);
  XCTAssertEqualObjects(result, self.mergeResult);
  TestAllTypes *result2 = [[self.mergeDestination copy] autorelease];
  XCTAssertNotEqualObjects(result2.data, self.mergeResult.data);
  XCTAssertNotEqualObjects(result2, self.mergeResult);
}

// =================================================================
// Required-field-related tests.

- (TestRequired *)testRequiredInitialized {
  TestRequired *message = [TestRequired message];
  [message setA:1];
  [message setB:2];
  [message setC:3];
  return message;
}

- (void)testRequired {
  TestRequired *message = [TestRequired message];

  XCTAssertFalse(message.initialized);
  [message setA:1];
  XCTAssertFalse(message.initialized);
  [message setB:1];
  XCTAssertFalse(message.initialized);
  [message setC:1];
  XCTAssertTrue(message.initialized);
}

- (void)testRequiredForeign {
  TestRequiredForeign *message = [TestRequiredForeign message];

  XCTAssertTrue(message.initialized);

  [message setOptionalMessage:[TestRequired message]];
  XCTAssertFalse(message.initialized);

  [message setOptionalMessage:self.testRequiredInitialized];
  XCTAssertTrue(message.initialized);

  [message.repeatedMessageArray addObject:[TestRequired message]];
  XCTAssertFalse(message.initialized);

  [message.repeatedMessageArray removeAllObjects];
  [message.repeatedMessageArray addObject:self.testRequiredInitialized];
  XCTAssertTrue(message.initialized);
}

- (void)testRequiredExtension {
  TestAllExtensions *message = [TestAllExtensions message];

  XCTAssertTrue(message.initialized);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:TestRequired_extension_Single() value:[TestRequired message]];
#else
  [message setExtension:[TestRequired single] value:[TestRequired message]];
#endif
  XCTAssertFalse(message.initialized);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:TestRequired_extension_Single() value:self.testRequiredInitialized];
#else
  [message setExtension:[TestRequired single] value:self.testRequiredInitialized];
#endif
  XCTAssertTrue(message.initialized);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message addExtension:TestRequired_extension_Multi() value:[TestRequired message]];
#else
  [message addExtension:[TestRequired multi] value:[TestRequired message]];
#endif
  XCTAssertFalse(message.initialized);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:TestRequired_extension_Multi() index:0 value:self.testRequiredInitialized];
#else
  [message setExtension:[TestRequired multi] index:0 value:self.testRequiredInitialized];
#endif
  XCTAssertTrue(message.initialized);
}

- (void)testDataFromUninitialized {
  TestRequired *message = [TestRequired message];
  NSData *data = [message data];
  // In DEBUG, the data generation will fail, but in non DEBUG, it passes
  // because the check isn't done (for speed).
#ifdef DEBUG
  XCTAssertNil(data);
#else
  XCTAssertNotNil(data);
  XCTAssertFalse(message.initialized);
#endif  // DEBUG
}

- (void)testInitialized {
  // We're mostly testing that no exception is thrown.
  TestRequired *message = [TestRequired message];
  XCTAssertFalse(message.initialized);
}

- (void)testDataFromNestedUninitialized {
  TestRequiredForeign *message = [TestRequiredForeign message];
  [message setOptionalMessage:[TestRequired message]];
  [message.repeatedMessageArray addObject:[TestRequired message]];
  [message.repeatedMessageArray addObject:[TestRequired message]];
  NSData *data = [message data];
  // In DEBUG, the data generation will fail, but in non DEBUG, it passes
  // because the check isn't done (for speed).
#ifdef DEBUG
  XCTAssertNil(data);
#else
  XCTAssertNotNil(data);
  XCTAssertFalse(message.initialized);
#endif  // DEBUG
}

- (void)testNestedInitialized {
  // We're mostly testing that no exception is thrown.

  TestRequiredForeign *message = [TestRequiredForeign message];
  [message setOptionalMessage:[TestRequired message]];
  [message.repeatedMessageArray addObject:[TestRequired message]];
  [message.repeatedMessageArray addObject:[TestRequired message]];

  XCTAssertFalse(message.initialized);
}

- (void)testParseUninitialized {
  NSError *error = nil;
  TestRequired *msg = [TestRequired parseFromData:GPBEmptyNSData() error:&error];
  // In DEBUG, the parse will fail, but in non DEBUG, it passes because
  // the check isn't done (for speed).
#ifdef DEBUG
  XCTAssertNil(msg);
  XCTAssertNotNil(error);
  XCTAssertEqualObjects(error.domain, GPBMessageErrorDomain);
  XCTAssertEqual(error.code, GPBMessageErrorCodeMissingRequiredField);
#else
  XCTAssertNotNil(msg);
  XCTAssertNil(error);
  XCTAssertFalse(msg.initialized);
#endif  // DEBUG
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

- (void)testCoding {
  GPBMessage *original = [self mergeResult];
  NSData *data = [NSKeyedArchiver archivedDataWithRootObject:original];
  id unarchivedObject = [NSKeyedUnarchiver unarchiveObjectWithData:data];

  XCTAssertEqualObjects(unarchivedObject, original);

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(unarchivedObject, original);
}

- (void)testSecureCoding {
  GPBMessage *original = [self mergeResult];

  NSString *key = @"testing123";

  NSMutableData *data = [NSMutableData data];
  NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:data];
  [archiver setRequiresSecureCoding:YES];
  [archiver encodeObject:original forKey:key];
  [archiver finishEncoding];

  NSKeyedUnarchiver *unarchiver = [[NSKeyedUnarchiver alloc] initForReadingWithData:data];
  [unarchiver setRequiresSecureCoding:YES];
  id unarchivedObject = [unarchiver decodeObjectOfClass:[GPBMessage class] forKey:key];
  [unarchiver finishDecoding];

  XCTAssertEqualObjects(unarchivedObject, original);

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(unarchivedObject, original);
}

- (void)testSecureCodingCorruptData {
  // Truncated varint for field 1 (optional_int32).
  NSData *corruptBytes = DataFromBytes(0x08, 0xff, 0xff);
  // Stray end-group tag at top level (field 1, wire type 4).
  NSData *strayEndGroupBytes = DataFromBytes(0x0c);
  static char kWatcherKey;

  // 1. Direct -initWithCoder: with SetErrorAndReturn semantics releases self and reports error.
  for (NSData *badData in @[ corruptBytes, strayEndGroupBytes ]) {
    BOOL deallocated = NO;
    @autoreleasepool {
      TestAllTypes *allocated = [TestAllTypes alloc];
      GPBTestDeallocWatcher *watcher = [[GPBTestDeallocWatcher alloc] initWithFlag:&deallocated];
      objc_setAssociatedObject(allocated, &kWatcherKey, watcher, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [watcher release];

      GPBTestCorruptArchiveCoder *coder = [[GPBTestCorruptArchiveCoder alloc] initWithValue:badData
                                                                                throwOnFail:NO
                                                                              throwOnDecode:NO
                                                                               failOnDecode:NO];
      TestAllTypes *result = [allocated initWithCoder:coder];
      XCTAssertNil(result);
      XCTAssertTrue(deallocated);
      XCTAssertNotNil(coder.recordedError);
      XCTAssertEqualObjects(coder.recordedError.domain, GPBCodedInputStreamErrorDomain);
      [coder release];
    }
  }

  // 2. Direct -initWithCoder: with RaiseException semantics still releases self before throwing.
  {
    BOOL deallocated = NO;
    @autoreleasepool {
      TestAllTypes *allocated = [TestAllTypes alloc];
      GPBTestDeallocWatcher *watcher = [[GPBTestDeallocWatcher alloc] initWithFlag:&deallocated];
      objc_setAssociatedObject(allocated, &kWatcherKey, watcher, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [watcher release];

      GPBTestCorruptArchiveCoder *coder =
          [[GPBTestCorruptArchiveCoder alloc] initWithValue:corruptBytes
                                                throwOnFail:YES
                                              throwOnDecode:NO
                                               failOnDecode:NO];
      XCTAssertThrowsSpecificNamed([allocated initWithCoder:coder], NSException,
                                   NSInvalidUnarchiveOperationException);
      XCTAssertTrue(deallocated);
      XCTAssertNotNil(coder.recordedError);
      [coder release];
    }
  }

  // 3. Direct -initWithCoder: releases self if decodeObjectOfClass:forKey: throws or fails coder.
  {
    BOOL deallocated = NO;
    @autoreleasepool {
      TestAllTypes *allocated = [TestAllTypes alloc];
      GPBTestDeallocWatcher *watcher = [[GPBTestDeallocWatcher alloc] initWithFlag:&deallocated];
      objc_setAssociatedObject(allocated, &kWatcherKey, watcher, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [watcher release];

      GPBTestCorruptArchiveCoder *coder = [[GPBTestCorruptArchiveCoder alloc] initWithValue:nil
                                                                                throwOnFail:NO
                                                                              throwOnDecode:YES
                                                                               failOnDecode:NO];
      XCTAssertThrowsSpecificNamed([allocated initWithCoder:coder], NSException,
                                   NSInvalidUnarchiveOperationException);
      XCTAssertTrue(deallocated);
      [coder release];
    }
  }

  {
    BOOL deallocated = NO;
    @autoreleasepool {
      TestAllTypes *allocated = [TestAllTypes alloc];
      GPBTestDeallocWatcher *watcher = [[GPBTestDeallocWatcher alloc] initWithFlag:&deallocated];
      objc_setAssociatedObject(allocated, &kWatcherKey, watcher, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [watcher release];

      GPBTestCorruptArchiveCoder *coder = [[GPBTestCorruptArchiveCoder alloc] initWithValue:nil
                                                                                throwOnFail:NO
                                                                              throwOnDecode:NO
                                                                               failOnDecode:YES];
      TestAllTypes *result = [allocated initWithCoder:coder];
      XCTAssertNil(result);
      XCTAssertTrue(deallocated);
      XCTAssertNotNil(coder.recordedError);
      [coder release];
    }
  }

  // 4. Direct -initWithCoder: rejects non-NSData objects without leaking self or throwing
  // unrecognized selector exceptions (covers non-secure coders and Foundation safe-plist bypass).
  for (id wrongTypeValue in @[ @"not_nsdata", @(123) ]) {
    BOOL deallocated = NO;
    @autoreleasepool {
      TestAllTypes *allocated = [TestAllTypes alloc];
      GPBTestDeallocWatcher *watcher = [[GPBTestDeallocWatcher alloc] initWithFlag:&deallocated];
      objc_setAssociatedObject(allocated, &kWatcherKey, watcher, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [watcher release];

      GPBTestCorruptArchiveCoder *coder =
          [[GPBTestCorruptArchiveCoder alloc] initWithValue:wrongTypeValue
                                                throwOnFail:NO
                                              throwOnDecode:NO
                                               failOnDecode:NO];
      TestAllTypes *result = [allocated initWithCoder:coder];
      XCTAssertNil(result);
      XCTAssertTrue(deallocated);
      XCTAssertEqualObjects(coder.recordedError.domain, NSCocoaErrorDomain);
      XCTAssertEqual(coder.recordedError.code, NSCoderReadCorruptError);
      [coder release];
    }
  }

  // 5. End-to-end NSKeyedArchiver / NSKeyedUnarchiver with corrupt GPBData and wrong value types.
  NSString *key = @"testingCorrupt";
  for (id badArchivedValue in @[ corruptBytes, @"not_nsdata", @(123), [NSUUID UUID] ]) {
    NSMutableData *archiveData = [NSMutableData data];
    NSKeyedArchiver *archiver = [[NSKeyedArchiver alloc] initForWritingWithMutableData:archiveData];
    [archiver setRequiresSecureCoding:YES];
    [archiver setClassName:NSStringFromClass([TestAllTypes class])
                  forClass:[GPBTestCorruptArchiveEncoder class]];
    GPBTestCorruptArchiveEncoder *encoder =
        [[GPBTestCorruptArchiveEncoder alloc] initWithValue:badArchivedValue];
    [archiver encodeObject:encoder forKey:key];
    [archiver finishEncoding];
    [encoder release];
    [archiver release];

    for (NSNumber *secureCoding in @[ @YES, @NO ]) {
      {
        NSKeyedUnarchiver *unarchiver =
            [[NSKeyedUnarchiver alloc] initForReadingWithData:archiveData];
        [unarchiver setRequiresSecureCoding:secureCoding.boolValue];
        unarchiver.decodingFailurePolicy = NSDecodingFailurePolicySetErrorAndReturn;
        id unarchivedObject = [unarchiver decodeObjectOfClass:[TestAllTypes class] forKey:key];
        [unarchiver finishDecoding];
        XCTAssertNil(unarchivedObject);
        XCTAssertNotNil(unarchiver.error);
        [unarchiver release];
      }

      {
        NSKeyedUnarchiver *unarchiver =
            [[NSKeyedUnarchiver alloc] initForReadingWithData:archiveData];
        [unarchiver setRequiresSecureCoding:secureCoding.boolValue];
        unarchiver.decodingFailurePolicy = NSDecodingFailurePolicyRaiseException;
        XCTAssertThrowsSpecificNamed([unarchiver decodeObjectOfClass:[TestAllTypes class]
                                                              forKey:key],
                                     NSException, NSInvalidUnarchiveOperationException);
        [unarchiver release];
      }
    }
  }
}

#pragma clang diagnostic pop

- (void)testObjectReset {
  // Tests a failure where clearing out defaults values caused an over release.
  TestAllTypes *message = [TestAllTypes message];
  message.hasOptionalNestedMessage = NO;
  [message setOptionalNestedMessage:[TestAllTypes_NestedMessage message]];
  message.hasOptionalNestedMessage = NO;
  [message setOptionalNestedMessage:[TestAllTypes_NestedMessage message]];
  [message setOptionalNestedMessage:nil];
  message.hasOptionalNestedMessage = NO;
}

- (void)testSettingHasToYes {
  TestAllTypes *message = [TestAllTypes message];
  XCTAssertThrows([message setHasOptionalNestedMessage:YES]);
}

- (void)testRoot {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotNil(Objc_Protobuf_Tests_UnittestRoot_Registry());
#else
  XCTAssertNotNil([UnittestRoot extensionRegistry]);
#endif
}

- (void)testGPBMessageSize {
  // See the note in GPBMessage_PackagePrivate.h about why we want to keep the
  // base instance size pointer size aligned.
  size_t messageSize = class_getInstanceSize([GPBMessage class]);
  XCTAssertEqual((messageSize % sizeof(void *)), (size_t)0,
                 @"Base size isn't pointer size aligned");

  // Since we add storage ourselves (see +allocWithZone: in GPBMessage), confirm
  // that the size of some generated classes is still the same as the base for
  // that logic to work as desired.
  size_t testMessageSize = class_getInstanceSize([TestAllTypes class]);
  XCTAssertEqual(testMessageSize, messageSize);
}

- (void)testInit {
  TestAllTypes *message = [TestAllTypes message];
  [self assertClear:message];
}

- (void)testAccessors {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];
  [self assertAllFieldsSet:message repeatedCount:kGPBDefaultRepeatCount];
}

- (void)testKVC_ValueForKey {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];
  [self assertAllFieldsKVCMatch:message];
}

- (void)testKVC_SetValue_ForKey {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFieldsViaKVC:message repeatedCount:kGPBDefaultRepeatCount];
  [self assertAllFieldsKVCMatch:message];
  [self assertAllFieldsSet:message repeatedCount:kGPBDefaultRepeatCount];
  [self assertAllFieldsKVCMatch:message];
}

- (void)testKVOBasic {
  TestAllTypes *message = [TestAllTypes message];
  GPBKVOTestObserver *observer =
      [[[GPBKVOTestObserver alloc] initWithObservee:message keyPath:@"optionalString"] autorelease];
  XCTAssertFalse(observer.didObserve);
  message.defaultString = @"Hello";
  XCTAssertFalse(observer.didObserve);
  message.optionalString = @"Hello";
  XCTAssertTrue(observer.didObserve);
}

- (void)testKVOAutocreate {
  TestAllTypes *message = [TestAllTypes message];
  GPBKVOTestObserver *autocreateObserver =
      [[[GPBKVOTestObserver alloc] initWithObservee:message
                                            keyPath:@"optionalImportMessage"] autorelease];
  GPBKVOTestObserver *innerFieldObserver =
      [[[GPBKVOTestObserver alloc] initWithObservee:message
                                            keyPath:@"optionalImportMessage.d"] autorelease];
  XCTAssertFalse(autocreateObserver.didObserve);
  XCTAssertFalse(innerFieldObserver.didObserve);

  int a = message.optionalImportMessage.d;
  XCTAssertEqual(a, 0);

  // Autocreation of fields is not observed by KVO when getting values.
  XCTAssertFalse(autocreateObserver.didObserve);
  XCTAssertFalse(innerFieldObserver.didObserve);

  message.optionalImportMessage.d = 2;

  // Autocreation of fields is not observed by KVO.
  // This is undefined behavior. The library makes no guarantees with regards
  // to KVO firing if an autocreation occurs as part of a setter.
  // This test exists just to be aware if the behavior changes.
  XCTAssertFalse(autocreateObserver.didObserve);

  // Values set inside of an autocreated field are observed.
  XCTAssertTrue(innerFieldObserver.didObserve);

  // Explicit setting of a message field is observed.
  message.optionalImportMessage = [ImportMessage message];
  XCTAssertTrue(autocreateObserver.didObserve);
}

- (void)testDescription {
  // No real test, just exercise code
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];

  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] init] autorelease];
  [ufs addFieldNumber:1234 fixed32:1234];
  [ufs addFieldNumber:2345 varint:54321];
  XCTAssertTrue([message mergeUnknownFields:ufs extensionRegistry:nil error:NULL]);

  NSString *description = [message description];
  XCTAssertGreaterThan([description length], 0U);

  GPBMessage *message2 = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message2 setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@1];

  [message2 addExtension:Objc_Protobuf_Tests_extension_RepeatedInt32Extension() value:@2];
#else
  [message2 setExtension:[UnittestRoot optionalInt32Extension] value:@1];

  [message2 addExtension:[UnittestRoot repeatedInt32Extension] value:@2];
#endif

  description = [message2 description];
  XCTAssertGreaterThan([description length], 0U);
}

- (void)testSetter {
  // Test to make sure that if we set a value that has a default value
  // with the default, that the has is set, and the value gets put into the
  // message correctly.
  TestAllTypes *message = [TestAllTypes message];
  GPBDescriptor *descriptor = [[message class] descriptor];
  XCTAssertNotNil(descriptor);
  GPBFieldDescriptor *fieldDescriptor = [descriptor fieldWithName:@"defaultInt32"];
  XCTAssertNotNil(fieldDescriptor);
  GPBGenericValue defaultValue = [fieldDescriptor defaultValue];
  [message setDefaultInt32:defaultValue.valueInt32];
  XCTAssertTrue(message.hasDefaultInt32);
  XCTAssertEqual(message.defaultInt32, defaultValue.valueInt32);

  // Do the same thing with an object type.
  message = [TestAllTypes message];
  fieldDescriptor = [descriptor fieldWithName:@"defaultString"];
  XCTAssertNotNil(fieldDescriptor);
  defaultValue = [fieldDescriptor defaultValue];
  [message setDefaultString:defaultValue.valueString];
  XCTAssertTrue(message.hasDefaultString);
  XCTAssertEqualObjects(message.defaultString, defaultValue.valueString);

  // Test default string type.
  message = [TestAllTypes message];
  XCTAssertEqualObjects(message.defaultString, @"hello");
  XCTAssertFalse(message.hasDefaultString);
  fieldDescriptor = [descriptor fieldWithName:@"defaultString"];
  XCTAssertNotNil(fieldDescriptor);
  defaultValue = [fieldDescriptor defaultValue];
  [message setDefaultString:defaultValue.valueString];
  XCTAssertEqualObjects(message.defaultString, @"hello");
  XCTAssertTrue(message.hasDefaultString);
  [message setDefaultString:nil];
  XCTAssertEqualObjects(message.defaultString, @"hello");
  XCTAssertFalse(message.hasDefaultString);
  message.hasDefaultString = NO;
  XCTAssertFalse(message.hasDefaultString);
  XCTAssertEqualObjects(message.defaultString, @"hello");

  // Test default bytes type.
  NSData *defaultBytes = [@"world" dataUsingEncoding:NSUTF8StringEncoding];
  XCTAssertEqualObjects(message.defaultBytes, defaultBytes);
  XCTAssertFalse(message.hasDefaultString);
  fieldDescriptor = [descriptor fieldWithName:@"defaultBytes"];
  XCTAssertNotNil(fieldDescriptor);
  defaultValue = [fieldDescriptor defaultValue];
  [message setDefaultBytes:defaultValue.valueData];
  XCTAssertEqualObjects(message.defaultBytes, defaultBytes);
  XCTAssertTrue(message.hasDefaultBytes);
  [message setDefaultBytes:nil];
  XCTAssertEqualObjects(message.defaultBytes, defaultBytes);
  XCTAssertFalse(message.hasDefaultBytes);
  message.hasDefaultBytes = NO;
  XCTAssertFalse(message.hasDefaultBytes);
  XCTAssertEqualObjects(message.defaultBytes, defaultBytes);

  // Test optional string.
  XCTAssertFalse(message.hasOptionalString);
  XCTAssertEqualObjects(message.optionalString, @"");
  XCTAssertFalse(message.hasOptionalString);
  message.optionalString = nil;
  XCTAssertFalse(message.hasOptionalString);
  XCTAssertEqualObjects(message.optionalString, @"");
  NSString *string = @"string";
  message.optionalString = string;
  XCTAssertEqualObjects(message.optionalString, string);
  XCTAssertTrue(message.hasOptionalString);
  message.optionalString = nil;
  XCTAssertFalse(message.hasOptionalString);
  XCTAssertEqualObjects(message.optionalString, @"");

  // Test oneof.
  XCTAssertFalse(message.hasOneofUint32);
  XCTAssertEqual(message.oneofUint32, 0U);
  XCTAssertEqual(message.oneofFieldOneOfCase, TestAllTypes_OneofField_OneOfCase_GPBUnsetOneOfCase);
  XCTAssertFalse(message.hasOneofUint32);
  [message setHasOneofUint32:NO];
  XCTAssertFalse(message.hasOneofUint32);
  XCTAssertEqual(message.oneofUint32, 0U);
  XCTAssertEqual(message.oneofFieldOneOfCase, TestAllTypes_OneofField_OneOfCase_GPBUnsetOneOfCase);
  message.oneofUint32 = 1;
  XCTAssertEqual(message.oneofUint32, 1);
  XCTAssertTrue(message.hasOneofUint32);
  XCTAssertEqual(message.oneofFieldOneOfCase, TestAllTypes_OneofField_OneOfCase_OneofUint32);
  [message setHasOneofUint32:NO];
  XCTAssertFalse(message.hasOneofUint32);
  XCTAssertEqual(message.oneofUint32, 0);
  XCTAssertEqual(message.oneofFieldOneOfCase, TestAllTypes_OneofField_OneOfCase_GPBUnsetOneOfCase);

  // Test optional data.
  XCTAssertFalse(message.hasOptionalBytes);
  XCTAssertEqualObjects(message.optionalBytes, GPBEmptyNSData());
  XCTAssertFalse(message.hasOptionalBytes);
  message.optionalBytes = nil;
  XCTAssertFalse(message.hasOptionalBytes);
  XCTAssertEqualObjects(message.optionalBytes, GPBEmptyNSData());
  NSData *data = [@"bytes" dataUsingEncoding:NSUTF8StringEncoding];
  message.optionalBytes = data;
  XCTAssertEqualObjects(message.optionalBytes, data);
  XCTAssertTrue(message.hasOptionalBytes);
  message.optionalBytes = nil;
  XCTAssertFalse(message.hasOptionalBytes);
  XCTAssertEqualObjects(message.optionalBytes, GPBEmptyNSData());

  // Test lazy message setting
  XCTAssertFalse(message.hasOptionalLazyMessage);
  XCTAssertNotNil(message.optionalLazyMessage);
  XCTAssertFalse(message.hasOptionalLazyMessage);
  message.hasOptionalLazyMessage = NO;
  XCTAssertFalse(message.hasOptionalLazyMessage);
  XCTAssertNotNil(message.optionalLazyMessage);
  XCTAssertFalse(message.hasOptionalLazyMessage);
  message.optionalLazyMessage = nil;
  XCTAssertFalse(message.hasOptionalLazyMessage);

  // Test nested messages
  XCTAssertFalse(message.hasOptionalLazyMessage);
  message.optionalLazyMessage.bb = 1;
  XCTAssertTrue(message.hasOptionalLazyMessage);
  XCTAssertEqual(message.optionalLazyMessage.bb, 1);
  XCTAssertNotNil(message.optionalLazyMessage);
  message.optionalLazyMessage = nil;
  XCTAssertFalse(message.hasOptionalLazyMessage);
  XCTAssertEqual(message.optionalLazyMessage.bb, 0);
  XCTAssertFalse(message.hasOptionalLazyMessage);
  XCTAssertNotNil(message.optionalLazyMessage);

  // -testDefaultSubMessages tests the "defaulting" handling of fields
  // containing messages.
}

- (void)testRepeatedSetters {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];
  [self modifyRepeatedFields:message];
  [self assertRepeatedFieldsModified:message repeatedCount:kGPBDefaultRepeatCount];
}

- (void)testClear {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];
  [self clearAllFields:message];
  [self assertClear:message];
  TestAllTypes *message2 = [TestAllTypes message];
  XCTAssertEqualObjects(message, message2);
}

- (void)testClearKVC {
  TestAllTypes *message = [TestAllTypes message];
  [self setAllFields:message repeatedCount:kGPBDefaultRepeatCount];
  [self clearAllFields:message];
  [self assertClear:message];
  [self assertClearKVC:message];
}

- (void)testClearExtension {
  // clearExtension() is not actually used in TestUtil, so try it manually.
  GPBMessage *message1 = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message1 setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@1];

  XCTAssertTrue([message1 hasExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()]);
  [message1 clearExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()];
  XCTAssertFalse([message1 hasExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()]);
#else
  [message1 setExtension:[UnittestRoot optionalInt32Extension] value:@1];

  XCTAssertTrue([message1 hasExtension:[UnittestRoot optionalInt32Extension]]);
  [message1 clearExtension:[UnittestRoot optionalInt32Extension]];
  XCTAssertFalse([message1 hasExtension:[UnittestRoot optionalInt32Extension]]);
#endif

  GPBMessage *message2 = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message2 addExtension:Objc_Protobuf_Tests_extension_RepeatedInt32Extension() value:@1];

  XCTAssertEqual(
      [[message2 getExtension:Objc_Protobuf_Tests_extension_RepeatedInt32Extension()] count],
      (NSUInteger)1);
  [message2 clearExtension:Objc_Protobuf_Tests_extension_RepeatedInt32Extension()];
  XCTAssertEqual(
      [[message2 getExtension:Objc_Protobuf_Tests_extension_RepeatedInt32Extension()] count],
      (NSUInteger)0);
#else
  [message2 addExtension:[UnittestRoot repeatedInt32Extension] value:@1];

  XCTAssertEqual([[message2 getExtension:[UnittestRoot repeatedInt32Extension]] count],
                 (NSUInteger)1);
  [message2 clearExtension:[UnittestRoot repeatedInt32Extension]];
  XCTAssertEqual([[message2 getExtension:[UnittestRoot repeatedInt32Extension]] count],
                 (NSUInteger)0);
#endif

  // Clearing an unset extension field shouldn't make the target message
  // visible.
  GPBMessage *message3 = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBMessage *extension_msg =
      [message3 getExtension:Objc_Protobuf_Tests_extension_RecursiveExtension()];
  XCTAssertFalse([message3 hasExtension:Objc_Protobuf_Tests_extension_RecursiveExtension()]);
  [extension_msg clearExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()];
  XCTAssertFalse([message3 hasExtension:Objc_Protobuf_Tests_extension_RecursiveExtension()]);
#else
  GPBMessage *extension_msg = [message3 getExtension:[UnittestObjcRoot recursiveExtension]];
  XCTAssertFalse([message3 hasExtension:[UnittestObjcRoot recursiveExtension]]);
  [extension_msg clearExtension:[UnittestRoot optionalInt32Extension]];
  XCTAssertFalse([message3 hasExtension:[UnittestObjcRoot recursiveExtension]]);
#endif
}

- (void)testDefaultingSubMessages {
  TestAllTypes *message = [TestAllTypes message];

  // Initially they should all not have values.

  XCTAssertFalse(message.hasOptionalGroup);
  XCTAssertFalse(message.hasOptionalNestedMessage);
  XCTAssertFalse(message.hasOptionalForeignMessage);
  XCTAssertFalse(message.hasOptionalImportMessage);
  XCTAssertFalse(message.hasOptionalPublicImportMessage);
  XCTAssertFalse(message.hasOptionalLazyMessage);

  // They should auto create something when fetched.

  TestAllTypes_OptionalGroup *optionalGroup = [message.optionalGroup retain];
  TestAllTypes_NestedMessage *optionalNestedMessage = [message.optionalNestedMessage retain];
  ForeignMessage *optionalForeignMessage = [message.optionalForeignMessage retain];
  ImportMessage *optionalImportMessage = [message.optionalImportMessage retain];
  PublicImportMessage *optionalPublicImportMessage = [message.optionalPublicImportMessage retain];
  TestAllTypes_NestedMessage *optionalLazyMessage = [message.optionalLazyMessage retain];

  XCTAssertNotNil(optionalGroup);
  XCTAssertNotNil(optionalNestedMessage);
  XCTAssertNotNil(optionalForeignMessage);
  XCTAssertNotNil(optionalImportMessage);
  XCTAssertNotNil(optionalPublicImportMessage);
  XCTAssertNotNil(optionalLazyMessage);

  // Although they were created, they should not respond to hasValue until that
  // submessage is mutated.

  XCTAssertFalse(message.hasOptionalGroup);
  XCTAssertFalse(message.hasOptionalNestedMessage);
  XCTAssertFalse(message.hasOptionalForeignMessage);
  XCTAssertFalse(message.hasOptionalImportMessage);
  XCTAssertFalse(message.hasOptionalPublicImportMessage);
  XCTAssertFalse(message.hasOptionalLazyMessage);

  // And they set that value back in to the message since the value created was
  // mutable (so a second fetch should give the same object).

  XCTAssertEqual(message.optionalGroup, optionalGroup);
  XCTAssertEqual(message.optionalNestedMessage, optionalNestedMessage);
  XCTAssertEqual(message.optionalForeignMessage, optionalForeignMessage);
  XCTAssertEqual(message.optionalImportMessage, optionalImportMessage);
  XCTAssertEqual(message.optionalPublicImportMessage, optionalPublicImportMessage);
  XCTAssertEqual(message.optionalLazyMessage, optionalLazyMessage);

  // And the default objects for a second message should be distinct (again,
  // since they are mutable, each needs their own copy).

  TestAllTypes *message2 = [TestAllTypes message];

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(message2.optionalGroup, optionalGroup);
  XCTAssertNotEqual(message2.optionalNestedMessage, optionalNestedMessage);
  XCTAssertNotEqual(message2.optionalForeignMessage, optionalForeignMessage);
  XCTAssertNotEqual(message2.optionalImportMessage, optionalImportMessage);
  XCTAssertNotEqual(message2.optionalPublicImportMessage, optionalPublicImportMessage);
  XCTAssertNotEqual(message2.optionalLazyMessage, optionalLazyMessage);

  // Setting the values to nil will clear the has flag, and on next access you
  // get back new submessages.

  message.optionalGroup = nil;
  message.optionalNestedMessage = nil;
  message.optionalForeignMessage = nil;
  message.optionalImportMessage = nil;
  message.optionalPublicImportMessage = nil;
  message.optionalLazyMessage = nil;

  XCTAssertFalse(message.hasOptionalGroup);
  XCTAssertFalse(message.hasOptionalNestedMessage);
  XCTAssertFalse(message.hasOptionalForeignMessage);
  XCTAssertFalse(message.hasOptionalImportMessage);
  XCTAssertFalse(message.hasOptionalPublicImportMessage);
  XCTAssertFalse(message.hasOptionalLazyMessage);

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(message.optionalGroup, optionalGroup);
  XCTAssertNotEqual(message.optionalNestedMessage, optionalNestedMessage);
  XCTAssertNotEqual(message.optionalForeignMessage, optionalForeignMessage);
  XCTAssertNotEqual(message.optionalImportMessage, optionalImportMessage);
  XCTAssertNotEqual(message.optionalPublicImportMessage, optionalPublicImportMessage);
  XCTAssertNotEqual(message.optionalLazyMessage, optionalLazyMessage);

  [optionalGroup release];
  [optionalNestedMessage release];
  [optionalForeignMessage release];
  [optionalImportMessage release];
  [optionalPublicImportMessage release];
  [optionalLazyMessage release];
}

- (void)testMultiplePointersToAutocreatedMessage {
  // Multiple objects pointing to the same autocreated message.
  TestAllTypes *message = [TestAllTypes message];
  TestAllTypes *message2 = [TestAllTypes message];
  message2.optionalGroup = message.optionalGroup;
  XCTAssertTrue([message2 hasOptionalGroup]);
  XCTAssertFalse([message hasOptionalGroup]);
  message2.optionalGroup.a = 42;
  XCTAssertTrue([message hasOptionalGroup]);
  XCTAssertTrue([message2 hasOptionalGroup]);
}

- (void)testCopyWithAutocreatedMessage {
  // Mutable copy should not copy autocreated messages.
  TestAllTypes *message = [TestAllTypes message];
  message.optionalGroup.a = 42;
  XCTAssertNotNil(message.optionalNestedMessage);
  TestAllTypes *message2 = [[message copy] autorelease];
  XCTAssertTrue([message2 hasOptionalGroup]);
  XCTAssertFalse([message2 hasOptionalNestedMessage]);

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(message.optionalNestedMessage, message2.optionalNestedMessage);
}

- (void)testClearAutocreatedSubmessage {
  // Call clear on an intermediate submessage should cause it to get recreated
  // on the next call.
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  TestRecursiveMessage *message_inner = [message.a.a.a retain];
  XCTAssertNotNil(message_inner);
  XCTAssertTrue(GPBWasMessageAutocreatedBy(message_inner, message.a.a));
  [message.a.a clear];
  XCTAssertFalse(GPBWasMessageAutocreatedBy(message_inner, message.a.a));

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(message.a.a.a, message_inner);
  [message_inner release];
}

- (void)testRetainAutocreatedSubmessage {
  // Should be able to retain autocreated submessage while the creator is
  // dealloced.
  TestAllTypes *message = [TestAllTypes message];

  ForeignMessage *subMessage;
  @autoreleasepool {
    TestAllTypes *message2 = [TestAllTypes message];
    subMessage = message2.optionalForeignMessage;  // Autocreated
    message.optionalForeignMessage = subMessage;
    XCTAssertTrue(GPBWasMessageAutocreatedBy(message.optionalForeignMessage, message2));
  }

  // Should be the same object, and should still be live.
  XCTAssertEqual(message.optionalForeignMessage, subMessage);
  XCTAssertNotNil([subMessage description]);
}

- (void)testSetNilAutocreatedSubmessage {
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  TestRecursiveMessage *message_inner = [message.a.a retain];
  XCTAssertFalse([message hasA]);
  XCTAssertFalse([message.a hasA]);
  message.a.a = nil;

  // |message.a| has to be made visible, but |message.a.a| was set to nil so
  // shouldn't be.
  XCTAssertTrue([message hasA]);
  XCTAssertFalse([message.a hasA]);

  // Setting submessage to nil should cause it to lose its creator.
  XCTAssertFalse(GPBWasMessageAutocreatedBy(message_inner, message.a));

  // After setting to nil, getting it again should create a new autocreated
  // message.
  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(message.a.a, message_inner);

  [message_inner release];
}

- (void)testSetDoesntHaveAutocreatedSubmessage {
  // Clearing submessage (set has == NO) should NOT cause it to lose its
  // creator.
  TestAllTypes *message = [TestAllTypes message];
  TestAllTypes_NestedMessage *nestedMessage = message.optionalNestedMessage;
  XCTAssertFalse([message hasOptionalNestedMessage]);
  [message setHasOptionalNestedMessage:NO];
  XCTAssertFalse([message hasOptionalNestedMessage]);
  XCTAssertEqual(message.optionalNestedMessage, nestedMessage);
}

- (void)testSetAutocreatedMessageBecomesVisible {
  // Setting a value should cause the submessage to appear to its creator.
  // Test this several levels deep.
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  message.a.a.a.a.i = 42;
  XCTAssertTrue([message hasA]);
  XCTAssertTrue([message.a hasA]);
  XCTAssertTrue([message.a.a hasA]);
  XCTAssertTrue([message.a.a.a hasA]);
  XCTAssertFalse([message.a.a.a.a hasA]);
  XCTAssertEqual(message.a.a.a.a.i, 42);
}

- (void)testClearUnsetFieldOfAutocreatedMessage {
  // Clearing an unset field should not cause the submessage to appear to its
  // creator.
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  message.a.a.a.a.hasI = NO;
  XCTAssertFalse([message hasA]);
  XCTAssertFalse([message.a hasA]);
  XCTAssertFalse([message.a.a hasA]);
  XCTAssertFalse([message.a.a.a hasA]);
}

- (void)testAutocreatedSubmessageAssignSkip {
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  TestRecursiveMessage *messageLevel1 = [message.a retain];
  TestRecursiveMessage *messageLevel2 = [message.a.a retain];
  TestRecursiveMessage *messageLevel3 = [message.a.a.a retain];
  TestRecursiveMessage *messageLevel4 = [message.a.a.a.a retain];
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel1, message));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel2, messageLevel1));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel3, messageLevel2));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel4, messageLevel3));

  // Test skipping over an autocreated submessage and ensure it gets unset.
  message.a = message.a.a;
  XCTAssertEqual(message.a, messageLevel2);
  XCTAssertTrue([message hasA]);
  XCTAssertEqual(message.a.a, messageLevel3);
  XCTAssertFalse([message.a hasA]);
  XCTAssertEqual(message.a.a.a, messageLevel4);
  XCTAssertFalse(GPBWasMessageAutocreatedBy(messageLevel1,
                                            message));  // Because it was orphaned.
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel2, messageLevel1));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel3, messageLevel2));

  [messageLevel1 release];
  [messageLevel2 release];
  [messageLevel3 release];
  [messageLevel4 release];
}

- (void)testAutocreatedSubmessageAssignLoop {
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  TestRecursiveMessage *messageLevel1 = [message.a retain];
  TestRecursiveMessage *messageLevel2 = [message.a.a retain];
  TestRecursiveMessage *messageLevel3 = [message.a.a.a retain];
  TestRecursiveMessage *messageLevel4 = [message.a.a.a.a retain];
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel1, message));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel2, messageLevel1));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel3, messageLevel2));
  XCTAssertTrue(GPBWasMessageAutocreatedBy(messageLevel4, messageLevel3));

  // Test a property with a loop. You'd never do this but at least ensure the
  // autocreated submessages behave sanely.
  message.a.a = message.a;
  XCTAssertTrue([message hasA]);
  XCTAssertEqual(message.a, messageLevel1);
  XCTAssertTrue([message.a hasA]);
  XCTAssertEqual(message.a.a, messageLevel1);
  XCTAssertTrue([message.a.a hasA]);
  XCTAssertEqual(message.a.a.a, messageLevel1);
  XCTAssertFalse(GPBWasMessageAutocreatedBy(messageLevel1,
                                            message));  // Because it was assigned.
  XCTAssertFalse(GPBWasMessageAutocreatedBy(messageLevel2,
                                            messageLevel1));  // Because it was orphaned.
  XCTAssertFalse([messageLevel2 hasA]);

  // Break the retain loop.
  message.a.a = nil;
  XCTAssertTrue([message hasA]);
  XCTAssertFalse([message.a hasA]);

  [messageLevel1 release];
  [messageLevel2 release];
  [messageLevel3 release];
  [messageLevel4 release];
}

- (void)testSetAutocreatedSubmessage {
  // Setting autocreated submessage to another value should cause the old one to
  // lose its creator.
  TestAllTypes *message = [TestAllTypes message];
  TestAllTypes_NestedMessage *nestedMessage = [message.optionalNestedMessage retain];

  message.optionalNestedMessage = [TestAllTypes_NestedMessage message];
  XCTAssertTrue([message hasOptionalNestedMessage]);
  XCTAssertTrue(message.optionalNestedMessage != nestedMessage);
  XCTAssertFalse(GPBWasMessageAutocreatedBy(nestedMessage, message));

  [nestedMessage release];
}

- (void)testSetAutocreatedSubmessageToSelf {
  // Setting submessage to itself should cause it to become visible.
  TestAllTypes *message = [TestAllTypes message];
  XCTAssertNotNil(message.optionalNestedMessage);
  XCTAssertFalse([message hasOptionalNestedMessage]);
  message.optionalNestedMessage = message.optionalNestedMessage;
  XCTAssertTrue([message hasOptionalNestedMessage]);
}

- (void)testAutocreatedSubmessageMemoryLeaks {
  // Test for memory leaks with autocreated submessages.
  TestRecursiveMessage *message;
  TestRecursiveMessage *messageLevel1;
  TestRecursiveMessage *messageLevel2;
  TestRecursiveMessage *messageLevel3;
  TestRecursiveMessage *messageLevel4;
  @autoreleasepool {
    message = [[TestRecursiveMessage alloc] init];
    messageLevel1 = [message.a retain];
    messageLevel2 = [message.a.a retain];
    messageLevel3 = [message.a.a.a retain];
    messageLevel4 = [message.a.a.a.a retain];
    message.a.i = 1;
  }

  XCTAssertEqual(message.retainCount, (NSUInteger)1);
  [message release];
  XCTAssertEqual(messageLevel1.retainCount, (NSUInteger)1);
  [messageLevel1 release];
  XCTAssertEqual(messageLevel2.retainCount, (NSUInteger)1);
  [messageLevel2 release];
  XCTAssertEqual(messageLevel3.retainCount, (NSUInteger)1);
  [messageLevel3 release];
  XCTAssertEqual(messageLevel4.retainCount, (NSUInteger)1);
  [messageLevel4 release];
}

- (void)testDefaultingArrays {
  // Basic tests for default creation of arrays in a message.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message2 = [TestRecursiveMessageWithRepeatedField message];

  // Simply accessing the array should not make any fields visible.
  XCTAssertNotNil(message.a.a.iArray);
  XCTAssertFalse([message hasA]);
  XCTAssertFalse([message.a hasA]);
  XCTAssertNotNil(message2.a.a.strArray);
  XCTAssertFalse([message2 hasA]);
  XCTAssertFalse([message2.a hasA]);

  // But adding an element to the array should.
  [message.a.a.iArray addValue:42];
  XCTAssertTrue([message hasA]);
  XCTAssertTrue([message.a hasA]);
  XCTAssertEqual([message.a.a.iArray count], (NSUInteger)1);
  [message2.a.a.strArray addObject:@"foo"];
  XCTAssertTrue([message2 hasA]);
  XCTAssertTrue([message2.a hasA]);
  XCTAssertEqual([message2.a.a.strArray count], (NSUInteger)1);
}

- (void)testAutocreatedArrayShared {
  // Multiple objects pointing to the same array.
  TestRecursiveMessageWithRepeatedField *message1a =
      [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message1b =
      [TestRecursiveMessageWithRepeatedField message];
  message1a.a.iArray = message1b.a.iArray;
  XCTAssertTrue([message1a hasA]);
  XCTAssertFalse([message1b hasA]);
  [message1a.a.iArray addValue:1];
  XCTAssertTrue([message1a hasA]);
  XCTAssertTrue([message1b hasA]);
  XCTAssertEqual(message1a.a.iArray, message1b.a.iArray);

  TestRecursiveMessageWithRepeatedField *message2a =
      [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message2b =
      [TestRecursiveMessageWithRepeatedField message];
  message2a.a.strArray = message2b.a.strArray;
  XCTAssertTrue([message2a hasA]);
  XCTAssertFalse([message2b hasA]);
  [message2a.a.strArray addObject:@"bar"];
  XCTAssertTrue([message2a hasA]);
  XCTAssertTrue([message2b hasA]);
  XCTAssertEqual(message2a.a.strArray, message2b.a.strArray);
}

- (void)testAutocreatedArrayCopy {
  // Copy should not copy autocreated arrays.
  TestAllTypes *message = [TestAllTypes message];
  XCTAssertNotNil(message.repeatedStringArray);
  XCTAssertNotNil(message.repeatedInt32Array);
  TestAllTypes *message2 = [[message copy] autorelease];
  // Pointer conparisions.
  XCTAssertNotEqual(message.repeatedStringArray, message2.repeatedStringArray);
  XCTAssertNotEqual(message.repeatedInt32Array, message2.repeatedInt32Array);

  // Mutable copy should copy empty arrays that were explicitly set (end up
  // with different objects that are equal).
  TestAllTypes *message3 = [TestAllTypes message];
  message3.repeatedInt32Array = [GPBInt32Array arrayWithValue:42];
  message3.repeatedStringArray = [NSMutableArray arrayWithObject:@"wee"];
  XCTAssertNotNil(message.repeatedInt32Array);
  XCTAssertNotNil(message.repeatedStringArray);
  TestAllTypes *message4 = [[message3 copy] autorelease];
  XCTAssertNotEqual(message3.repeatedInt32Array, message4.repeatedInt32Array);
  XCTAssertEqualObjects(message3.repeatedInt32Array, message4.repeatedInt32Array);
  XCTAssertNotEqual(message3.repeatedStringArray, message4.repeatedStringArray);
  XCTAssertEqualObjects(message3.repeatedStringArray, message4.repeatedStringArray);
}

- (void)testAutocreatedArrayRetain {
  // Should be able to retain autocreated array while the creator is dealloced.
  TestAllTypes *message = [TestAllTypes message];

  @autoreleasepool {
    TestAllTypes *message2 = [TestAllTypes message];
    message.repeatedInt32Array = message2.repeatedInt32Array;
    message.repeatedStringArray = message2.repeatedStringArray;
    // Pointer conparision
    XCTAssertEqual(message.repeatedInt32Array->_autocreator, message2);
    XCTAssertTrue([message.repeatedStringArray isKindOfClass:[GPBAutocreatedArray class]]);
    XCTAssertEqual(((GPBAutocreatedArray *)message.repeatedStringArray)->_autocreator, message2);
  }

  XCTAssertNil(message.repeatedInt32Array->_autocreator);
  XCTAssertTrue([message.repeatedStringArray isKindOfClass:[GPBAutocreatedArray class]]);
  XCTAssertNil(((GPBAutocreatedArray *)message.repeatedStringArray)->_autocreator);
}

- (void)testSetNilAutocreatedArray {
  // Setting array to nil should cause it to lose its delegate.
  TestAllTypes *message = [TestAllTypes message];
  GPBInt32Array *repeatedInt32Array = [message.repeatedInt32Array retain];
  GPBAutocreatedArray *repeatedStringArray =
      (GPBAutocreatedArray *)[message.repeatedStringArray retain];
  XCTAssertTrue([repeatedStringArray isKindOfClass:[GPBAutocreatedArray class]]);
  XCTAssertEqual(repeatedInt32Array->_autocreator, message);
  XCTAssertEqual(repeatedStringArray->_autocreator, message);
  message.repeatedInt32Array = nil;
  message.repeatedStringArray = nil;
  XCTAssertNil(repeatedInt32Array->_autocreator);
  XCTAssertNil(repeatedStringArray->_autocreator);
  [repeatedInt32Array release];
  [repeatedStringArray release];
}

- (void)testSetOverAutocreatedArrayAndSetAgain {
  // Ensure when dealing with replacing an array it is handled being either
  // an autocreated one or a straight NSArray.

  // The real test here is that nothing crashes while doing the work.
  TestAllTypes *message = [TestAllTypes message];
  [message.repeatedStringArray addObject:@"foo"];
  XCTAssertEqual(message.repeatedStringArray_Count, (NSUInteger)1);
  message.repeatedStringArray = [NSMutableArray arrayWithObjects:@"bar", @"bar2", nil];
  XCTAssertEqual(message.repeatedStringArray_Count, (NSUInteger)2);
  message.repeatedStringArray = [NSMutableArray arrayWithObject:@"baz"];
  XCTAssertEqual(message.repeatedStringArray_Count, (NSUInteger)1);
}

- (void)testReplaceAutocreatedArray {
  // Replacing array should orphan the old one and cause its creator to become
  // visible.
  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.iArray);
    XCTAssertFalse([message hasA]);
    GPBInt32Array *iArray = [message.a.iArray retain];
    XCTAssertEqual(iArray->_autocreator, message.a);  // Pointer comparison
    message.a.iArray = [GPBInt32Array arrayWithValue:1];
    XCTAssertTrue([message hasA]);
    XCTAssertNotEqual(message.a.iArray, iArray);  // Pointer comparison
    XCTAssertNil(iArray->_autocreator);
    [iArray release];
  }

  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.strArray);
    XCTAssertFalse([message hasA]);
    GPBAutocreatedArray *strArray = (GPBAutocreatedArray *)[message.a.strArray retain];
    XCTAssertTrue([strArray isKindOfClass:[GPBAutocreatedArray class]]);
    XCTAssertEqual(strArray->_autocreator, message.a);  // Pointer comparison
    message.a.strArray = [NSMutableArray arrayWithObject:@"foo"];
    XCTAssertTrue([message hasA]);
    XCTAssertNotEqual(message.a.strArray, strArray);  // Pointer comparison
    XCTAssertNil(strArray->_autocreator);
    [strArray release];
  }
}

- (void)testSetAutocreatedArrayToSelf {
  // Setting array to itself should cause it to become visible.
  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.iArray);
    XCTAssertFalse([message hasA]);
    message.a.iArray = message.a.iArray;
    XCTAssertTrue([message hasA]);
    XCTAssertNil(message.a.iArray->_autocreator);
  }

  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.strArray);
    XCTAssertFalse([message hasA]);
    message.a.strArray = message.a.strArray;
    XCTAssertTrue([message hasA]);
    XCTAssertTrue([message.a.strArray isKindOfClass:[GPBAutocreatedArray class]]);
    XCTAssertNil(((GPBAutocreatedArray *)message.a.strArray)->_autocreator);
  }
}

- (void)testAutocreatedArrayRemoveAllValues {
  // Calling removeAllValues on autocreated array should not cause it to be
  // visible.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  [message.a.iArray removeAll];
  XCTAssertFalse([message hasA]);
  [message.a.strArray removeAllObjects];
  XCTAssertFalse([message hasA]);
}

- (void)testDefaultingMaps {
  // Basic tests for default creation of maps in a message.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message2 = [TestRecursiveMessageWithRepeatedField message];

  // Simply accessing the map should not make any fields visible.
  XCTAssertNotNil(message.a.a.iToI);
  XCTAssertFalse([message hasA]);
  XCTAssertFalse([message.a hasA]);
  XCTAssertNotNil(message2.a.a.strToStr);
  XCTAssertFalse([message2 hasA]);
  XCTAssertFalse([message2.a hasA]);

  // But adding an element to the map should.
  [message.a.a.iToI setInt32:100 forKey:200];
  XCTAssertTrue([message hasA]);
  XCTAssertTrue([message.a hasA]);
  XCTAssertEqual([message.a.a.iToI count], (NSUInteger)1);
  [message2.a.a.strToStr setObject:@"foo" forKey:@"bar"];
  XCTAssertTrue([message2 hasA]);
  XCTAssertTrue([message2.a hasA]);
  XCTAssertEqual([message2.a.a.strToStr count], (NSUInteger)1);
}

- (void)testAutocreatedMapShared {
  // Multiple objects pointing to the same map.
  TestRecursiveMessageWithRepeatedField *message1a =
      [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message1b =
      [TestRecursiveMessageWithRepeatedField message];
  message1a.a.iToI = message1b.a.iToI;
  XCTAssertTrue([message1a hasA]);
  XCTAssertFalse([message1b hasA]);
  [message1a.a.iToI setInt32:1 forKey:2];
  XCTAssertTrue([message1a hasA]);
  XCTAssertTrue([message1b hasA]);
  XCTAssertEqual(message1a.a.iToI, message1b.a.iToI);

  TestRecursiveMessageWithRepeatedField *message2a =
      [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *message2b =
      [TestRecursiveMessageWithRepeatedField message];
  message2a.a.strToStr = message2b.a.strToStr;
  XCTAssertTrue([message2a hasA]);
  XCTAssertFalse([message2b hasA]);
  [message2a.a.strToStr setObject:@"bar" forKey:@"foo"];
  XCTAssertTrue([message2a hasA]);
  XCTAssertTrue([message2b hasA]);
  XCTAssertEqual(message2a.a.strToStr, message2b.a.strToStr);
}

- (void)testAutocreatedTypedMapWireMergeViaReadMessage {
  TestRecursiveMessageWithRepeatedField *source = [TestRecursiveMessageWithRepeatedField message];
  [source.iToI setInt32:42 forKey:7];
  NSData *delimited = [source delimitedData];
  XCTAssertNotNil(delimited);

  TestRecursiveMessageWithRepeatedField *parent = [TestRecursiveMessageWithRepeatedField message];
  XCTAssertEqual(parent.a.iToI.count, (NSUInteger)0);
  XCTAssertFalse(parent.hasA);
  XCTAssertEqual(parent.a.iToI->_autocreator, parent.a);

  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimited];
  [input readMessage:parent.a extensionRegistry:nil];

  XCTAssertTrue(parent.hasA);
  XCTAssertNil(parent.a.iToI->_autocreator);
  int32_t value = 0;
  XCTAssertTrue([parent.a.iToI getInt32:&value forKey:7]);
  XCTAssertEqual(value, 42);

  NSData *parentData = [parent data];
  XCTAssertNotNil(parentData);
  NSError *error = nil;
  TestRecursiveMessageWithRepeatedField *roundTripped =
      [TestRecursiveMessageWithRepeatedField parseFromData:parentData error:&error];
  XCTAssertNil(error);
  XCTAssertTrue(roundTripped.hasA);
  value = 0;
  XCTAssertTrue([roundTripped.a.iToI getInt32:&value forKey:7]);
  XCTAssertEqual(value, 42);
}

- (void)testAutocreatedTypedMapSharedWireMerge {
  TestRecursiveMessageWithRepeatedField *source = [TestRecursiveMessageWithRepeatedField message];
  [source.iToI setInt32:99 forKey:3];
  NSData *wireData = [source data];
  XCTAssertNotNil(wireData);

  TestRecursiveMessageWithRepeatedField *messageA = [TestRecursiveMessageWithRepeatedField message];
  TestRecursiveMessageWithRepeatedField *messageB = [TestRecursiveMessageWithRepeatedField message];
  messageA.a.iToI = messageB.a.iToI;
  XCTAssertTrue(messageA.hasA);
  XCTAssertFalse(messageB.hasA);
  XCTAssertEqual(messageA.a.iToI->_autocreator, messageB.a);

  NSError *error = nil;
  XCTAssertTrue([messageA.a mergeFromData:wireData extensionRegistry:nil error:&error]);
  XCTAssertNil(error);

  XCTAssertTrue(messageB.hasA);
  XCTAssertNil(messageB.a.iToI->_autocreator);
  NSData *messageBData = [messageB data];
  XCTAssertNotNil(messageBData);
  TestRecursiveMessageWithRepeatedField *roundTripped =
      [TestRecursiveMessageWithRepeatedField parseFromData:messageBData error:&error];
  XCTAssertNil(error);
  XCTAssertTrue(roundTripped.hasA);
  int32_t value = 0;
  XCTAssertTrue([roundTripped.a.iToI getInt32:&value forKey:3]);
  XCTAssertEqual(value, 99);
}

- (void)testAutocreatedBoolMapWireMergeViaReadMessage {
  Message2 *source = [Message2 message];
  [source.mapBoolBool setBool:YES forKey:YES];
  NSData *delimited = [source delimitedData];
  XCTAssertNotNil(delimited);

  Message2 *parent = [Message2 message];
  XCTAssertEqual(parent.optionalMessage.mapBoolBool.count, (NSUInteger)0);
  XCTAssertFalse(parent.hasOptionalMessage);
  XCTAssertEqual(parent.optionalMessage.mapBoolBool->_autocreator, parent.optionalMessage);

  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimited];
  [input readMessage:parent.optionalMessage extensionRegistry:nil];

  XCTAssertTrue(parent.hasOptionalMessage);
  XCTAssertNil(parent.optionalMessage.mapBoolBool->_autocreator);
  BOOL value = NO;
  XCTAssertTrue([parent.optionalMessage.mapBoolBool getBool:&value forKey:YES]);
  XCTAssertTrue(value);

  NSData *parentData = [parent data];
  XCTAssertNotNil(parentData);
  NSError *error = nil;
  Message2 *roundTripped = [Message2 parseFromData:parentData error:&error];
  XCTAssertNil(error);
  XCTAssertTrue(roundTripped.hasOptionalMessage);
  value = NO;
  XCTAssertTrue([roundTripped.optionalMessage.mapBoolBool getBool:&value forKey:YES]);
  XCTAssertTrue(value);
}

- (void)testAutocreatedEnumMapValidEntryWireMerge {
  Message2 *source = [Message2 message];
  [source.mapInt32Enum setEnum:Message2_Enum_Bar forKey:7];
  NSData *delimited = [source delimitedData];
  XCTAssertNotNil(delimited);

  Message2 *parent = [Message2 message];
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum.count, (NSUInteger)0);
  XCTAssertFalse(parent.hasOptionalMessage);
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum->_autocreator, parent.optionalMessage);

  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimited];
  [input readMessage:parent.optionalMessage extensionRegistry:nil];

  XCTAssertTrue(parent.hasOptionalMessage);
  XCTAssertNil(parent.optionalMessage.mapInt32Enum->_autocreator);
  int32_t value = 0;
  XCTAssertTrue([parent.optionalMessage.mapInt32Enum getEnum:&value forKey:7]);
  XCTAssertEqual(value, Message2_Enum_Bar);

  NSData *parentData = [parent data];
  XCTAssertNotNil(parentData);
  NSError *error = nil;
  Message2 *roundTripped = [Message2 parseFromData:parentData error:&error];
  XCTAssertNil(error);
  XCTAssertTrue(roundTripped.hasOptionalMessage);
  value = 0;
  XCTAssertTrue([roundTripped.optionalMessage.mapInt32Enum getEnum:&value forKey:7]);
  XCTAssertEqual(value, Message2_Enum_Bar);
}

- (void)testAutocreatedEnumMapUnknownEntryDoesNotPromoteSharedAutocreator {
  Message2 *source = [Message2 message];
  [source.mapInt32Enum setRawValue:999 forKey:7];
  NSData *wireData = [source data];
  XCTAssertNotNil(wireData);

  Message2 *messageA = [Message2 message];
  Message2 *messageB = [Message2 message];
  messageA.optionalMessage.mapInt32Enum = messageB.optionalMessage.mapInt32Enum;
  XCTAssertTrue(messageA.hasOptionalMessage);
  XCTAssertFalse(messageB.hasOptionalMessage);
  XCTAssertEqual(messageA.optionalMessage.mapInt32Enum->_autocreator, messageB.optionalMessage);

  NSError *error = nil;
  XCTAssertTrue([messageA.optionalMessage mergeFromData:wireData
                                      extensionRegistry:nil
                                                  error:&error]);
  XCTAssertNil(error);

  XCTAssertEqual(messageA.optionalMessage.mapInt32Enum.count, (NSUInteger)0);
  XCTAssertFalse(messageB.hasOptionalMessage);
  XCTAssertEqual(messageB.optionalMessage.mapInt32Enum->_autocreator, messageB.optionalMessage);
  GPBUnknownFields *unknowns =
      [[[GPBUnknownFields alloc] initFromMessage:messageA.optionalMessage] autorelease];
  XCTAssertFalse(unknowns.empty);
}

- (void)testAutocreatedEnumMapUnknownEntryPromotesParentViaUnknownFields {
  Message2 *source = [Message2 message];
  [source.mapInt32Enum setRawValue:999 forKey:7];
  NSData *delimited = [source delimitedData];
  XCTAssertNotNil(delimited);

  Message2 *parent = [Message2 message];
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum.count, (NSUInteger)0);
  XCTAssertFalse(parent.hasOptionalMessage);
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum->_autocreator, parent.optionalMessage);

  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimited];
  [input readMessage:parent.optionalMessage extensionRegistry:nil];

  XCTAssertTrue(parent.hasOptionalMessage);
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum.count, (NSUInteger)0);
  XCTAssertEqual(parent.optionalMessage.mapInt32Enum->_autocreator, parent.optionalMessage);
  GPBUnknownFields *unknowns =
      [[[GPBUnknownFields alloc] initFromMessage:parent.optionalMessage] autorelease];
  XCTAssertFalse(unknowns.empty);
}

- (void)testAutocreatedMapCopy {
  // Copy should not copy autocreated maps.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  XCTAssertNotNil(message.strToStr);
  XCTAssertNotNil(message.iToI);
  TestRecursiveMessageWithRepeatedField *message2 = [[message copy] autorelease];
  // Pointer conparisions.
  XCTAssertNotEqual(message.strToStr, message2.strToStr);
  XCTAssertNotEqual(message.iToI, message2.iToI);

  // Mutable copy should copy empty arrays that were explicitly set (end up
  // with different objects that are equal).
  TestRecursiveMessageWithRepeatedField *message3 = [TestRecursiveMessageWithRepeatedField message];
  message3.iToI = [[[GPBInt32Int32Dictionary alloc] init] autorelease];
  [message3.iToI setInt32:10 forKey:20];
  message3.strToStr = [NSMutableDictionary dictionaryWithObject:@"abc" forKey:@"123"];
  XCTAssertNotNil(message.iToI);
  XCTAssertNotNil(message.iToI);
  TestRecursiveMessageWithRepeatedField *message4 = [[message3 copy] autorelease];
  XCTAssertNotEqual(message3.iToI, message4.iToI);
  XCTAssertEqualObjects(message3.iToI, message4.iToI);
  XCTAssertNotEqual(message3.strToStr, message4.strToStr);
  XCTAssertEqualObjects(message3.strToStr, message4.strToStr);
}

- (void)testAutocreatedMapRetain {
  // Should be able to retain autocreated map while the creator is dealloced.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];

  @autoreleasepool {
    TestRecursiveMessageWithRepeatedField *message2 =
        [TestRecursiveMessageWithRepeatedField message];
    message.iToI = message2.iToI;
    message.strToStr = message2.strToStr;
    // Pointer conparision
    XCTAssertEqual(message.iToI->_autocreator, message2);
    XCTAssertTrue([message.strToStr isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(((GPBAutocreatedDictionary *)message.strToStr)->_autocreator, message2);
  }

  XCTAssertNil(message.iToI->_autocreator);
  XCTAssertTrue([message.strToStr isKindOfClass:[GPBAutocreatedDictionary class]]);
  XCTAssertNil(((GPBAutocreatedDictionary *)message.strToStr)->_autocreator);
}

- (void)testSetNilAutocreatedMap {
  // Setting map to nil should cause it to lose its delegate.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  GPBInt32Int32Dictionary *iToI = [message.iToI retain];
  GPBAutocreatedDictionary *strToStr = (GPBAutocreatedDictionary *)[message.strToStr retain];
  XCTAssertTrue([strToStr isKindOfClass:[GPBAutocreatedDictionary class]]);
  XCTAssertEqual(iToI->_autocreator, message);
  XCTAssertEqual(strToStr->_autocreator, message);
  message.iToI = nil;
  message.strToStr = nil;
  XCTAssertNil(iToI->_autocreator);
  XCTAssertNil(strToStr->_autocreator);
  [iToI release];
  [strToStr release];
}

- (void)testSetOverAutocreatedMapAndSetAgain {
  // Ensure when dealing with replacing a map it is handled being either
  // an autocreated one or a straight NSDictionary.

  // The real test here is that nothing crashes while doing the work.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  message.strToStr[@"foo"] = @"bar";
  XCTAssertEqual(message.strToStr_Count, (NSUInteger)1);
  message.strToStr =
      [NSMutableDictionary dictionaryWithObjectsAndKeys:@"bar", @"key1", @"baz", @"key2", nil];
  XCTAssertEqual(message.strToStr_Count, (NSUInteger)2);
  message.strToStr = [NSMutableDictionary dictionaryWithObject:@"baz" forKey:@"mumble"];
  XCTAssertEqual(message.strToStr_Count, (NSUInteger)1);
}

- (void)testReplaceAutocreatedMap {
  // Replacing map should orphan the old one and cause its creator to become
  // visible.
  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.iToI);
    XCTAssertFalse([message hasA]);
    GPBInt32Int32Dictionary *iToI = [message.a.iToI retain];
    XCTAssertEqual(iToI->_autocreator, message.a);  // Pointer comparison
    message.a.iToI = [[[GPBInt32Int32Dictionary alloc] init] autorelease];
    [message.a.iToI setInt32:6 forKey:7];
    XCTAssertTrue([message hasA]);
    XCTAssertNotEqual(message.a.iToI, iToI);  // Pointer comparison
    XCTAssertNil(iToI->_autocreator);
    [iToI release];
  }

  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.strToStr);
    XCTAssertFalse([message hasA]);
    GPBAutocreatedDictionary *strToStr = (GPBAutocreatedDictionary *)[message.a.strToStr retain];
    XCTAssertTrue([strToStr isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(strToStr->_autocreator, message.a);  // Pointer comparison
    message.a.strToStr = [NSMutableDictionary dictionaryWithObject:@"abc" forKey:@"def"];
    XCTAssertTrue([message hasA]);
    XCTAssertNotEqual(message.a.strToStr, strToStr);  // Pointer comparison
    XCTAssertNil(strToStr->_autocreator);
    [strToStr release];
  }
}

- (void)testSetAutocreatedMapToSelf {
  // Setting map to itself should cause it to become visible.
  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.iToI);
    XCTAssertFalse([message hasA]);
    message.a.iToI = message.a.iToI;
    XCTAssertTrue([message hasA]);
    XCTAssertNil(message.a.iToI->_autocreator);
  }

  {
    TestRecursiveMessageWithRepeatedField *message =
        [TestRecursiveMessageWithRepeatedField message];
    XCTAssertNotNil(message.a);
    XCTAssertNotNil(message.a.strToStr);
    XCTAssertFalse([message hasA]);
    message.a.strToStr = message.a.strToStr;
    XCTAssertTrue([message hasA]);
    XCTAssertTrue([message.a.strToStr isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertNil(((GPBAutocreatedDictionary *)message.a.strToStr)->_autocreator);
  }
}

- (void)testAutocreatedMapRemoveAllValues {
  // Calling removeAll on autocreated map should not cause it to be visible.
  TestRecursiveMessageWithRepeatedField *message = [TestRecursiveMessageWithRepeatedField message];
  [message.a.iToI removeAll];
  XCTAssertFalse([message hasA]);
  [message.a.strToStr removeAllObjects];
  XCTAssertFalse([message hasA]);
}

- (void)testExtensionAccessors {
  TestAllExtensions *message = [TestAllExtensions message];
  [self setAllExtensions:message repeatedCount:kGPBDefaultRepeatCount];
  [self assertAllExtensionsSet:message repeatedCount:kGPBDefaultRepeatCount];
}

- (void)testExtensionRepeatedSetters {
  TestAllExtensions *message = [TestAllExtensions message];
  [self setAllExtensions:message repeatedCount:kGPBDefaultRepeatCount];
  [self modifyRepeatedExtensions:message];
  [self assertRepeatedExtensionsModified:message repeatedCount:kGPBDefaultRepeatCount];
}

- (void)testExtensionDefaults {
  [self assertExtensionsClear:[TestAllExtensions message]];
}

- (void)testExtensionIsEquals {
  TestAllExtensions *message = [TestAllExtensions message];
  [self setAllExtensions:message repeatedCount:kGPBDefaultRepeatCount];
  [self modifyRepeatedExtensions:message];
  TestAllExtensions *message2 = [TestAllExtensions message];
  [self setAllExtensions:message2 repeatedCount:kGPBDefaultRepeatCount];
  XCTAssertFalse([message isEqual:message2]);
  message2 = [TestAllExtensions message];
  [self setAllExtensions:message2 repeatedCount:kGPBDefaultRepeatCount];
  [self modifyRepeatedExtensions:message2];
  XCTAssertEqualObjects(message, message2);
}

- (void)testExtensionsMergeFrom {
  TestAllExtensions *message = [TestAllExtensions message];
  [self setAllExtensions:message repeatedCount:kGPBDefaultRepeatCount];
  [self modifyRepeatedExtensions:message];

  message = [TestAllExtensions message];
  [self setAllExtensions:message repeatedCount:kGPBDefaultRepeatCount];
  TestAllExtensions *message2 = [TestAllExtensions message];
  [self modifyRepeatedExtensions:message2];
  [message2 mergeFrom:message];

  XCTAssertEqualObjects(message, message2);
}

- (void)testClosedEnumsInExtensions {
  // Only unknown values.

  NSData *data =
      DataFromCStr("\xA8\x01\x0A"      // optional_nested_enum_extension set to 10
                   "\x98\x03\x0B"      // repeated_nested_enum_extension set to 11
                   "\xA2\x03\x01\x0C"  // repeated_foreign_enum_extension set to 12 (packed)
      );
  NSError *error = nil;

  TestAllExtensions *msg = [TestAllExtensions parseFromData:data
                                          extensionRegistry:[self extensionRegistry]
                                                      error:&error];
  XCTAssertNil(error);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([msg hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension()]);
#else
  XCTAssertFalse([msg hasExtension:[UnittestRoot optionalNestedEnumExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([msg hasExtension:Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension()]);
#else
  XCTAssertFalse([msg hasExtension:[UnittestRoot repeatedNestedEnumExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([msg hasExtension:Objc_Protobuf_Tests_extension_RepeatedForeignEnumExtension()]);
#else
  XCTAssertFalse([msg hasExtension:[UnittestRoot repeatedForeignEnumExtension]]);
#endif

  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] initFromMessage:msg] autorelease];
  XCTAssertEqual(ufs.count, 3);
  uint64_t varint;
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot optionalNestedEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 10);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot repeatedNestedEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 11);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_RepeatedForeignEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot repeatedForeignEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 12);

  // Unknown and known, the known come though an unknown go to unknown fields.

  data = DataFromCStr(
      "\xA8\x01\x01"              // optional_nested_enum_extension set to 1
      "\xA8\x01\x0A"              // optional_nested_enum_extension set to 10
      "\xA8\x01\x02"              // optional_nested_enum_extension set to 2
      "\x98\x03\x02"              // repeated_nested_enum_extension set to 2
      "\x98\x03\x0B"              // repeated_nested_enum_extension set to 11
      "\x98\x03\x03"              // repeated_nested_enum_extension set to 3
      "\xA2\x03\x03\x04\x0C\x06"  // repeated_foreign_enum_extension set to 4, 12, 6 (packed)
  );
  error = nil;

  msg = [TestAllExtensions parseFromData:data
                       extensionRegistry:[self extensionRegistry]
                                   error:&error];
  XCTAssertNil(error);

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([msg hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension()]);
#else
  XCTAssertTrue([msg hasExtension:[UnittestRoot optionalNestedEnumExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqualObjects(
      [msg getExtension:Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension()], @2);
#else
  XCTAssertEqualObjects([msg getExtension:[UnittestRoot optionalNestedEnumExtension]], @2);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([msg hasExtension:Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension()]);
#else
  XCTAssertTrue([msg hasExtension:[UnittestRoot repeatedNestedEnumExtension]]);
#endif
  id expected = @[ @2, @3 ];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqualObjects(
      [msg getExtension:Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension()], expected);
#else
  XCTAssertEqualObjects([msg getExtension:[UnittestRoot repeatedNestedEnumExtension]], expected);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([msg hasExtension:Objc_Protobuf_Tests_extension_RepeatedForeignEnumExtension()]);
#else
  XCTAssertTrue([msg hasExtension:[UnittestRoot repeatedForeignEnumExtension]]);
#endif
  expected = @[ @4, @6 ];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqualObjects(
      [msg getExtension:Objc_Protobuf_Tests_extension_RepeatedForeignEnumExtension()], expected);
#else
  XCTAssertEqualObjects([msg getExtension:[UnittestRoot repeatedForeignEnumExtension]], expected);
#endif

  ufs = [[[GPBUnknownFields alloc] initFromMessage:msg] autorelease];
  XCTAssertEqual(ufs.count, 3);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot optionalNestedEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 10);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot repeatedNestedEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 11);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([ufs
      getFirst:Objc_Protobuf_Tests_extension_RepeatedForeignEnumExtension().fieldNumber
#else
  XCTAssertTrue([ufs getFirst:[UnittestRoot repeatedForeignEnumExtension].fieldNumber
#endif
        varint:&varint]);
  XCTAssertEqual(varint, 12);
}

- (void)testDefaultingExtensionMessages {
  TestAllExtensions *message = [TestAllExtensions message];

  // Initially they should all not have values.

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalNestedMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalForeignMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalPublicImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalLazyMessageExtension]]);
#endif

  // They should auto create something when fetched.

  TestAllTypes_OptionalGroup *optionalGroup =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()];
#else
      [message getExtension:[UnittestRoot optionalGroupExtension]];
#endif
  TestAllTypes_NestedMessage *optionalNestedMessage =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()];
#else
      [message getExtension:[UnittestRoot optionalNestedMessageExtension]];
#endif
  ForeignMessage *optionalForeignMessage =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()];
#else
      [message getExtension:[UnittestRoot optionalForeignMessageExtension]];
#endif
  ImportMessage *optionalImportMessage =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()];
#else
      [message getExtension:[UnittestRoot optionalImportMessageExtension]];
#endif
  PublicImportMessage *optionalPublicImportMessage =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()];
#else
      [message getExtension:[UnittestRoot optionalPublicImportMessageExtension]];
#endif
  TestAllTypes_NestedMessage *optionalLazyMessage =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()];
#else
      [message getExtension:[UnittestRoot optionalLazyMessageExtension]];
#endif

  XCTAssertNotNil(optionalGroup);
  XCTAssertNotNil(optionalNestedMessage);
  XCTAssertNotNil(optionalForeignMessage);
  XCTAssertNotNil(optionalImportMessage);
  XCTAssertNotNil(optionalPublicImportMessage);
  XCTAssertNotNil(optionalLazyMessage);

  // Although it auto-created empty messages, it should not show that it has
  // them.

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalNestedMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalForeignMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalPublicImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalLazyMessageExtension]]);
#endif

  // And they set that value back in to the message since the value created was
  // mutable (so a second fetch should give the same object).

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual([message getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()],
                 optionalGroup);
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalGroupExtension]], optionalGroup);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalNestedMessageExtension]],
#endif
      optionalNestedMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalForeignMessageExtension]],
#endif
      optionalForeignMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalImportMessageExtension]],
#endif
      optionalImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalPublicImportMessageExtension]],
#endif
      optionalPublicImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalLazyMessageExtension]],
#endif
      optionalLazyMessage);

  // And the default objects for a second message should be distinct (again,
  // since they are mutable, each needs their own copy).

  TestAllExtensions *message2 = [TestAllExtensions message];

  // Intentionally doing a pointer comparison.
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual([message2 getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()],
                    optionalGroup);
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalGroupExtension]], optionalGroup);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual(
      [message2 getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()],
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalNestedMessageExtension]],
#endif
      optionalNestedMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual(
      [message2 getExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()],
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalForeignMessageExtension]],
#endif
      optionalForeignMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual(
      [message2 getExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()],
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalImportMessageExtension]],
#endif
      optionalImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual(
      [message2 getExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()],
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalPublicImportMessageExtension]],
#endif
      optionalPublicImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertNotEqual(
      [message2 getExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()],
#else
  XCTAssertNotEqual([message2 getExtension:[UnittestRoot optionalLazyMessageExtension]],
#endif
      optionalLazyMessage);

  // Clear values, and on next access you get back new submessages.

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalGroupExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalGroupExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalNestedMessageExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalForeignMessageExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalImportMessageExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()
                  value:nil];
#else
  [message setExtension:[UnittestRoot optionalPublicImportMessageExtension] value:nil];
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message setExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension() value:nil];
#else
  [message setExtension:[UnittestRoot optionalLazyMessageExtension] value:nil];
#endif

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalGroupExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalNestedMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalForeignMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalPublicImportMessageExtension]]);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertFalse(
      [message hasExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()]);
#else
  XCTAssertFalse([message hasExtension:[UnittestRoot optionalLazyMessageExtension]]);
#endif

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual([message getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()],
                 optionalGroup);
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalGroupExtension]], optionalGroup);
#endif
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalNestedMessageExtension]],
#endif
      optionalNestedMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalForeignMessageExtension]],
#endif
      optionalForeignMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalImportMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalImportMessageExtension]],
#endif
      optionalImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalPublicImportMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalPublicImportMessageExtension]],
#endif
      optionalPublicImportMessage);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertEqual(
      [message getExtension:Objc_Protobuf_Tests_extension_OptionalLazyMessageExtension()],
#else
  XCTAssertEqual([message getExtension:[UnittestRoot optionalLazyMessageExtension]],
#endif
      optionalLazyMessage);
}

- (void)testMultiplePointersToAutocreatedExtension {
  // 2 objects point to the same auto-created extension. One should "has" it.
  // The other should not.
  TestAllExtensions *message = [TestAllExtensions message];
  TestAllExtensions *message2 = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *extension = Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *extension = [UnittestRoot optionalGroupExtension];
#endif
  [message setExtension:extension value:[message2 getExtension:extension]];
  XCTAssertEqual([message getExtension:extension], [message2 getExtension:extension]);
  XCTAssertFalse([message2 hasExtension:extension]);
  XCTAssertTrue([message hasExtension:extension]);

  TestAllTypes_OptionalGroup *extensionValue = [message2 getExtension:extension];
  extensionValue.a = 1;
  XCTAssertTrue([message2 hasExtension:extension]);
  XCTAssertTrue([message hasExtension:extension]);
}

- (void)testCopyWithAutocreatedExtension {
  // Mutable copy shouldn't copy autocreated extensions.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *optionalGroupExtension =
      Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *optionalGroupExtension = [UnittestRoot optionalGroupExtension];
#endif
  GPBExtensionDescriptor *optionalNestedMessageExtension =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
      Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension();
#else
      [UnittestRoot optionalNestedMessageExtension];
#endif
  TestAllTypes_OptionalGroup *optionalGroup = [message getExtension:optionalGroupExtension];
  optionalGroup.a = 42;
  XCTAssertNotNil(optionalGroup);
  XCTAssertNotNil([message getExtension:optionalNestedMessageExtension]);
  XCTAssertTrue([message hasExtension:optionalGroupExtension]);
  XCTAssertFalse([message hasExtension:optionalNestedMessageExtension]);

  TestAllExtensions *message2 = [[message copy] autorelease];

  // message2 should end up with its own copy of the optional group.
  XCTAssertTrue([message2 hasExtension:optionalGroupExtension]);
  XCTAssertEqualObjects([message getExtension:optionalGroupExtension],
                        [message2 getExtension:optionalGroupExtension]);
  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual([message getExtension:optionalGroupExtension],
                    [message2 getExtension:optionalGroupExtension]);

  XCTAssertFalse([message2 hasExtension:optionalNestedMessageExtension]);
  // Intentionally doing a pointer comparison (auto creation should be
  // different)
  XCTAssertNotEqual([message getExtension:optionalNestedMessageExtension],
                    [message2 getExtension:optionalNestedMessageExtension]);
}

- (void)testClearMessageAutocreatedExtension {
  // Call clear should cause it to recreate its autocreated extensions.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *optionalGroupExtension =
      Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *optionalGroupExtension = [UnittestRoot optionalGroupExtension];
#endif
  TestAllTypes_OptionalGroup *optionalGroup =
      [[message getExtension:optionalGroupExtension] retain];
  [message clear];
  TestAllTypes_OptionalGroup *optionalGroupNew = [message getExtension:optionalGroupExtension];

  // Intentionally doing a pointer comparison.
  XCTAssertNotEqual(optionalGroup, optionalGroupNew);
  [optionalGroup release];
}

- (void)testRetainAutocreatedExtension {
  // Should be able to retain autocreated extension while the creator is
  // dealloced.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *optionalGroupExtension =
      Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *optionalGroupExtension = [UnittestRoot optionalGroupExtension];
#endif

  @autoreleasepool {
    TestAllExtensions *message2 = [TestAllExtensions message];
    [message setExtension:optionalGroupExtension
                    value:[message2 getExtension:optionalGroupExtension]];
    XCTAssertTrue(
        GPBWasMessageAutocreatedBy([message getExtension:optionalGroupExtension], message2));
  }

  XCTAssertFalse(
      GPBWasMessageAutocreatedBy([message getExtension:optionalGroupExtension], message));
}

- (void)testClearAutocreatedExtension {
  // Clearing autocreated extension should NOT cause it to lose its creator.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *optionalGroupExtension =
      Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *optionalGroupExtension = [UnittestRoot optionalGroupExtension];
#endif
  TestAllTypes_OptionalGroup *optionalGroup =
      [[message getExtension:optionalGroupExtension] retain];
  [message clearExtension:optionalGroupExtension];
  TestAllTypes_OptionalGroup *optionalGroupNew = [message getExtension:optionalGroupExtension];
  XCTAssertEqual(optionalGroup, optionalGroupNew);
  XCTAssertFalse([message hasExtension:optionalGroupExtension]);
  [optionalGroup release];

  // Clearing autocreated extension should not cause its creator to become
  // visible
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *recursiveExtension = Objc_Protobuf_Tests_extension_RecursiveExtension();
#else
  GPBExtensionDescriptor *recursiveExtension = [UnittestObjcRoot recursiveExtension];
#endif
  TestAllExtensions *message_lvl2 = [message getExtension:recursiveExtension];
  TestAllExtensions *message_lvl3 = [message_lvl2 getExtension:recursiveExtension];
  [message_lvl3 clearExtension:recursiveExtension];
  XCTAssertFalse([message hasExtension:recursiveExtension]);
}

- (void)testSetAutocreatedExtensionBecomesVisible {
  // Setting an extension should cause the extension to appear to its creator.
  // Test this several levels deep.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *recursiveExtension = Objc_Protobuf_Tests_extension_RecursiveExtension();
#else
  GPBExtensionDescriptor *recursiveExtension = [UnittestObjcRoot recursiveExtension];
#endif
  TestAllExtensions *message_lvl2 = [message getExtension:recursiveExtension];
  TestAllExtensions *message_lvl3 = [message_lvl2 getExtension:recursiveExtension];
  TestAllExtensions *message_lvl4 = [message_lvl3 getExtension:recursiveExtension];
  XCTAssertFalse([message hasExtension:recursiveExtension]);
  XCTAssertFalse([message_lvl2 hasExtension:recursiveExtension]);
  XCTAssertFalse([message_lvl3 hasExtension:recursiveExtension]);
  XCTAssertFalse([message_lvl4 hasExtension:recursiveExtension]);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [message_lvl4 setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@(1)];
#else
  [message_lvl4 setExtension:[UnittestRoot optionalInt32Extension] value:@(1)];
#endif
  XCTAssertTrue([message hasExtension:recursiveExtension]);
  XCTAssertTrue([message_lvl2 hasExtension:recursiveExtension]);
  XCTAssertTrue([message_lvl3 hasExtension:recursiveExtension]);
  XCTAssertFalse([message_lvl4 hasExtension:recursiveExtension]);
  XCTAssertFalse(GPBWasMessageAutocreatedBy(message_lvl4, message_lvl3));
  XCTAssertFalse(GPBWasMessageAutocreatedBy(message_lvl3, message_lvl2));
  XCTAssertFalse(GPBWasMessageAutocreatedBy(message_lvl2, message));
}

- (void)testSetAutocreatedExtensionToSelf {
  // Setting extension to itself should cause it to become visible.
  TestAllExtensions *message = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *optionalGroupExtension =
      Objc_Protobuf_Tests_extension_OptionalGroupExtension();
#else
  GPBExtensionDescriptor *optionalGroupExtension = [UnittestRoot optionalGroupExtension];
#endif
  XCTAssertNotNil([message getExtension:optionalGroupExtension]);
  XCTAssertFalse([message hasExtension:optionalGroupExtension]);
  [message setExtension:optionalGroupExtension value:[message getExtension:optionalGroupExtension]];
  XCTAssertTrue([message hasExtension:optionalGroupExtension]);
}

- (void)testAutocreatedExtensionMemoryLeaks {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *recursiveExtension = Objc_Protobuf_Tests_extension_RecursiveExtension();
#else
  GPBExtensionDescriptor *recursiveExtension = [UnittestObjcRoot recursiveExtension];
#endif

  // Test for memory leaks with autocreated extensions.
  TestAllExtensions *message;
  TestAllExtensions *message_lvl2;
  TestAllExtensions *message_lvl3;
  TestAllExtensions *message_lvl4;
  @autoreleasepool {
    message = [[TestAllExtensions alloc] init];
    message_lvl2 = [[message getExtension:recursiveExtension] retain];
    message_lvl3 = [[message_lvl2 getExtension:recursiveExtension] retain];
    message_lvl4 = [[message_lvl3 getExtension:recursiveExtension] retain];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message_lvl2 setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@(1)];
#else
    [message_lvl2 setExtension:[UnittestRoot optionalInt32Extension] value:@(1)];
#endif
  }

  XCTAssertEqual(message.retainCount, (NSUInteger)1);
  @autoreleasepool {
    [message release];
  }
  XCTAssertEqual(message_lvl2.retainCount, (NSUInteger)1);
  @autoreleasepool {
    [message_lvl2 release];
  }
  XCTAssertEqual(message_lvl3.retainCount, (NSUInteger)1);
  @autoreleasepool {
    [message_lvl3 release];
  }
  XCTAssertEqual(message_lvl4.retainCount, (NSUInteger)1);
  [message_lvl4 release];
}

- (void)testSetExtensionWithAutocreatedValue {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *recursiveExtension = Objc_Protobuf_Tests_extension_RecursiveExtension();
#else
  GPBExtensionDescriptor *recursiveExtension = [UnittestObjcRoot recursiveExtension];
#endif

  TestAllExtensions *message;
  @autoreleasepool {
    message = [[TestAllExtensions alloc] init];
    [message getExtension:recursiveExtension];
  }

  // This statements checks that the extension value isn't accidentally
  // dealloced when removing it from the autocreated map.
  [message setExtension:recursiveExtension value:[message getExtension:recursiveExtension]];
  XCTAssertTrue([message hasExtension:recursiveExtension]);
  [message release];
}

- (void)testRecursion {
  TestRecursiveMessage *message = [TestRecursiveMessage message];
  XCTAssertNotNil(message.a);
  XCTAssertNotNil(message.a.a);
  XCTAssertEqual(message.a.a.i, 0);
}

- (void)testGenerateAndParseUnknownMessage {
  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] init] autorelease];
  [ufs addFieldNumber:1234 varint:5678];
  GPBMessage *message = [GPBMessage message];
  XCTAssertTrue([message mergeUnknownFields:ufs extensionRegistry:nil error:NULL]);
  NSData *data = [message data];
  GPBMessage *message2 = [GPBMessage parseFromData:data extensionRegistry:nil error:NULL];
  XCTAssertEqualObjects(message, message2);
}

- (void)testDelimitedWriteAndParseMultipleMessages {
  GPBUnknownFields *ufs1 = [[[GPBUnknownFields alloc] init] autorelease];
  [ufs1 addFieldNumber:1234 varint:5678];
  GPBMessage *message1 = [GPBMessage message];
  XCTAssertTrue([message1 mergeUnknownFields:ufs1 extensionRegistry:nil error:NULL]);

  GPBUnknownFields *ufs2 = [[[GPBUnknownFields alloc] init] autorelease];
  [ufs2 addFieldNumber:2345 fixed32:6789];
  [ufs2 addFieldNumber:3456 fixed32:7890];
  GPBMessage *message2 = [GPBMessage message];
  XCTAssertTrue([message2 mergeUnknownFields:ufs2 extensionRegistry:nil error:NULL]);

  NSMutableData *delimitedData = [NSMutableData data];
  [delimitedData appendData:[message1 delimitedData]];
  [delimitedData appendData:[message2 delimitedData]];
  GPBCodedInputStream *input = [GPBCodedInputStream streamWithData:delimitedData];
  GPBMessage *message3 = [GPBMessage parseDelimitedFromCodedInputStream:input
                                                      extensionRegistry:nil
                                                                  error:NULL];
  GPBMessage *message4 = [GPBMessage parseDelimitedFromCodedInputStream:input
                                                      extensionRegistry:nil
                                                                  error:NULL];
  XCTAssertEqualObjects(message1, message3);
  XCTAssertEqualObjects(message2, message4);
}

- (void)testDuplicateEnums {
  XCTAssertEqual(TestEnumWithDupValue_Foo1, TestEnumWithDupValue_Foo2);
}

- (void)testWeirdDefaults {
  ObjcWeirdDefaults *message = [ObjcWeirdDefaults message];
  GPBDescriptor *descriptor = [[message class] descriptor];
  GPBFieldDescriptor *fieldDesc = [descriptor fieldWithName:@"foo"];
  XCTAssertNotNil(fieldDesc);
  XCTAssertTrue(fieldDesc.hasDefaultValue);
  XCTAssertFalse(message.hasFoo);
  XCTAssertEqualObjects(message.foo, @"");

  fieldDesc = [descriptor fieldWithName:@"bar"];
  XCTAssertNotNil(fieldDesc);
  XCTAssertTrue(fieldDesc.hasDefaultValue);
  XCTAssertFalse(message.hasBar);
  XCTAssertEqualObjects(message.bar, GPBEmptyNSData());
}

- (void)testEnumDescriptorFromExtensionDescriptor {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *extDescriptor =
      Objc_Protobuf_Tests_extension_OptionalForeignEnumExtension();
#else
  GPBExtensionDescriptor *extDescriptor = [UnittestRoot optionalForeignEnumExtension];
#endif
  XCTAssertEqual(extDescriptor.dataType, GPBDataTypeEnum);
  GPBEnumDescriptor *enumDescriptor = extDescriptor.enumDescriptor;
  GPBEnumDescriptor *expectedDescriptor = ForeignEnum_EnumDescriptor();
  XCTAssertEqualObjects(enumDescriptor, expectedDescriptor);
}

- (void)testPropertyNaming {
  // names.cc has some special handing to get proper all caps for a few cases to
  // meet objc developer expectations.
  //
  // This "test" confirms that the expected names are generated, otherwise the
  // test itself will fail to compile.
  ObjCPropertyNaming *msg = [ObjCPropertyNaming message];
  // On their own, at the end, in the middle.
  msg.URL = @"good";
  msg.thumbnailURL = @"good";
  msg.URLFoo = @"good";
  msg.someURLBlah = @"good";
  msg.HTTP = @"good";
  msg.HTTPS = @"good";
  // No caps since it was "urls".
  [msg.urlsArray addObject:@"good"];
}

- (void)testEnumNaming {
  // names.cc has some interesting cases to deal with in
  // EnumValueName/EnumValueShortName.  Confirm that things generated as
  // expected.

  // This block just has to compile to confirm we got the expected types/names.
  // The *_IsValidValue() calls are just there to keep the projects warnings
  // flags happy by providing use of the variables/values.

  Foo aFoo = Foo_SerializedSize;
  Foo_IsValidValue(aFoo);
  aFoo = Foo_Size;
  Foo_IsValidValue(aFoo);

  Category_Enum aCat = Category_Enum_Red;
  Category_Enum_IsValidValue(aCat);

  Time aTime = Time_Base;
  Time_IsValidValue(aTime);
  aTime = Time_SomethingElse;
  Time_IsValidValue(aTime);

  // This block confirms the names in the descriptors is what we wanted.

  GPBEnumDescriptor *descriptor;
  NSString *valueName;

  descriptor = Foo_EnumDescriptor();
  XCTAssertNotNil(descriptor);
  XCTAssertEqualObjects(@"Foo", descriptor.name);
  valueName = [descriptor enumNameForValue:Foo_SerializedSize];
  XCTAssertEqualObjects(@"Foo_SerializedSize", valueName);
  valueName = [descriptor enumNameForValue:Foo_Size];
  XCTAssertEqualObjects(@"Foo_Size", valueName);

  descriptor = Category_Enum_EnumDescriptor();
  XCTAssertNotNil(descriptor);
  XCTAssertEqualObjects(@"Category_Enum", descriptor.name);
  valueName = [descriptor enumNameForValue:Category_Enum_Red];
  XCTAssertEqualObjects(@"Category_Enum_Red", valueName);

  descriptor = Time_EnumDescriptor();
  XCTAssertNotNil(descriptor);
  XCTAssertEqualObjects(@"Time", descriptor.name);
  valueName = [descriptor enumNameForValue:Time_Base];
  XCTAssertEqualObjects(@"Time_Base", valueName);
  valueName = [descriptor enumNameForValue:Time_SomethingElse];
  XCTAssertEqualObjects(@"Time_SomethingElse", valueName);
}

- (void)testNegativeEnums {
  EnumTestMsg *msg = [EnumTestMsg message];

  // Defaults
  XCTAssertEqual(msg.foo, EnumTestMsg_MyEnum_Zero);
  XCTAssertEqual(msg.bar, EnumTestMsg_MyEnum_One);
  XCTAssertEqual(msg.baz, EnumTestMsg_MyEnum_NegOne);
  // Bounce to wire and back.
  NSData *data = [msg data];
  XCTAssertNotNil(data);
  EnumTestMsg *msgPrime = [EnumTestMsg parseFromData:data error:NULL];
  XCTAssertEqualObjects(msgPrime, msg);
  XCTAssertEqual(msgPrime.foo, EnumTestMsg_MyEnum_Zero);
  XCTAssertEqual(msgPrime.bar, EnumTestMsg_MyEnum_One);
  XCTAssertEqual(msgPrime.baz, EnumTestMsg_MyEnum_NegOne);

  // Other values
  msg.bar = EnumTestMsg_MyEnum_Two;
  msg.baz = EnumTestMsg_MyEnum_NegTwo;
  XCTAssertEqual(msg.bar, EnumTestMsg_MyEnum_Two);
  XCTAssertEqual(msg.baz, EnumTestMsg_MyEnum_NegTwo);
  // Bounce to wire and back.
  data = [msg data];
  XCTAssertNotNil(data);
  msgPrime = [EnumTestMsg parseFromData:data error:NULL];
  XCTAssertEqualObjects(msgPrime, msg);
  XCTAssertEqual(msgPrime.foo, EnumTestMsg_MyEnum_Zero);
  XCTAssertEqual(msgPrime.bar, EnumTestMsg_MyEnum_Two);
  XCTAssertEqual(msgPrime.baz, EnumTestMsg_MyEnum_NegTwo);

  // Repeated field (shouldn't ever be an issue since developer has to use the
  // right GPBArray methods themselves).
  msg.mumbleArray = [GPBEnumArray arrayWithValidationFunction:EnumTestMsg_MyEnum_IsValidValue];
  [msg.mumbleArray addValue:EnumTestMsg_MyEnum_Zero];
  [msg.mumbleArray addValue:EnumTestMsg_MyEnum_One];
  [msg.mumbleArray addValue:EnumTestMsg_MyEnum_Two];
  [msg.mumbleArray addValue:EnumTestMsg_MyEnum_NegOne];
  [msg.mumbleArray addValue:EnumTestMsg_MyEnum_NegTwo];
  XCTAssertEqual([msg.mumbleArray valueAtIndex:0], EnumTestMsg_MyEnum_Zero);
  XCTAssertEqual([msg.mumbleArray valueAtIndex:1], EnumTestMsg_MyEnum_One);
  XCTAssertEqual([msg.mumbleArray valueAtIndex:2], EnumTestMsg_MyEnum_Two);
  XCTAssertEqual([msg.mumbleArray valueAtIndex:3], EnumTestMsg_MyEnum_NegOne);
  XCTAssertEqual([msg.mumbleArray valueAtIndex:4], EnumTestMsg_MyEnum_NegTwo);
  // Bounce to wire and back.
  data = [msg data];
  XCTAssertNotNil(data);
  msgPrime = [EnumTestMsg parseFromData:data error:NULL];
  XCTAssertEqualObjects(msgPrime, msg);
  XCTAssertEqual([msgPrime.mumbleArray valueAtIndex:0], EnumTestMsg_MyEnum_Zero);
  XCTAssertEqual([msgPrime.mumbleArray valueAtIndex:1], EnumTestMsg_MyEnum_One);
  XCTAssertEqual([msgPrime.mumbleArray valueAtIndex:2], EnumTestMsg_MyEnum_Two);
  XCTAssertEqual([msgPrime.mumbleArray valueAtIndex:3], EnumTestMsg_MyEnum_NegOne);
  XCTAssertEqual([msgPrime.mumbleArray valueAtIndex:4], EnumTestMsg_MyEnum_NegTwo);
}

- (void)testCloseEnumsValuesOutOfRange {
  // The unknown values should all make it into the unknown fields.
  EnumTestMsg *msg1 = [EnumTestMsg message];
  msg1.bar = EnumTestMsg_MyEnum_NegTwo;
  msg1.baz = EnumTestMsg_MyEnum_Two;
  [msg1.mumbleArray addValue:EnumTestMsg_MyEnum_Two];
  [msg1.mumbleArray addValue:EnumTestMsg_MyEnum_NegTwo];

  NSData *data = [msg1 data];
  XCTAssertNotNil(data);

  EnumTestMsgPrime *msg2 = [EnumTestMsgPrime parseFromData:data error:NULL];
  XCTAssertNotNil(msg2);
  XCTAssertEqualObjects(data, [msg2 data]);
  XCTAssertFalse(msg2.hasBar);
  XCTAssertFalse(msg2.hasBaz);
  XCTAssertEqual(msg2.mumbleArray_Count, 0U);

  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] initFromMessage:msg2] autorelease];
  XCTAssertEqual(ufs.count, 4U);
  uint64_t varint;
  XCTAssertTrue([ufs getFirst:EnumTestMsg_FieldNumber_Bar varint:&varint]);
  XCTAssertEqual(varint, (uint64_t)EnumTestMsg_MyEnum_NegTwo);
  XCTAssertTrue([ufs getFirst:EnumTestMsg_FieldNumber_Baz varint:&varint]);
  XCTAssertEqual(varint, (uint64_t)EnumTestMsg_MyEnum_Two);
  NSArray<GPBUnknownField *> *fields = [ufs fields:EnumTestMsg_FieldNumber_MumbleArray];
  XCTAssertEqual(fields.count, 2U);
  XCTAssertEqual(fields[0].varint, (uint64_t)EnumTestMsg_MyEnum_Two);
  XCTAssertEqual(fields[1].varint, (uint64_t)EnumTestMsg_MyEnum_NegTwo);
}

- (void)testReservedWordNaming {
  // names.cc has some special handing to make sure that some "reserved" objc
  // names get renamed in a way so they don't conflict.
  //
  // This "test" confirms that the expected names are generated,
  // otherwise the test itself will fail to compile.
  self_Class *msg = [self_Class message];

  // Some ObjC/C/C++ keywords.
  msg.className_p = msg.hasClassName_p;
  msg.cmd = msg.hasCmd;
  msg.nullable_p = msg.hasNullable_p;
  msg.typeof_p = msg.hasTypeof_p;
  msg.instancetype_p = msg.hasInstancetype_p;
  msg.nil_p = msg.hasNil_p;
  msg.instancetype_p = msg.hasInstancetype_p;
  msg.public_p = msg.hasPublic_p;

  // Some that would override NSObject methods
  msg.camltype = msg.hasCamltype;
  msg.isNsdictionary = msg.hasIsNsdictionary;
  msg.dealloc_p = msg.hasDealloc_p;
  msg.zone_p = msg.hasZone_p;
  msg.accessibilityLabel_p = msg.hasAccessibilityLabel_p;

  // Some that we shouldn't need to handle.
  msg.atomic = msg.hasAtomic;
  msg.nonatomic = msg.hasNonatomic;
  msg.strong = msg.hasStrong;
  msg.nullResettable = msg.hasNullResettable;

  // Some that would override GPBMessage methods
  msg.clear_p = msg.hasClear_p;
  msg.data_p = msg.hasData_p;

  // Some MacTypes
  msg.fixed = msg.hasFixed;
  msg.style = msg.hasStyle;

  // Some C Identifiers
  msg.generic = msg.hasGeneric;
  msg.block = msg.hasBlock;
}

- (void)testOneBasedEnumHolder {
  // Test case for https://github.com/protocolbuffers/protobuf/issues/1453
  // Message with no explicit defaults, but a non zero default for an enum.
  MessageWithOneBasedEnum *enumMsg = [MessageWithOneBasedEnum message];
  XCTAssertEqual(enumMsg.enumField, MessageWithOneBasedEnum_OneBasedEnum_One);
}

- (void)testBoolOffsetUsage {
  // Bools use storage within has_bits; this test ensures that this is honored
  // in all places where things should crash or fail based on reading out of
  // field storage instead.
  BoolOnlyMessage *msg1 = [BoolOnlyMessage message];
  BoolOnlyMessage *msg2 = [BoolOnlyMessage message];

  msg1.boolField1 = YES;
  msg2.boolField1 = YES;
  msg1.boolField3 = YES;
  msg2.boolField3 = YES;
  msg1.boolField5 = YES;
  msg2.boolField5 = YES;
  msg1.boolField7 = YES;
  msg2.boolField7 = YES;
  msg1.boolField9 = YES;
  msg2.boolField9 = YES;
  msg1.boolField11 = YES;
  msg2.boolField11 = YES;
  msg1.boolField13 = YES;
  msg2.boolField13 = YES;
  msg1.boolField15 = YES;
  msg2.boolField15 = YES;
  msg1.boolField17 = YES;
  msg2.boolField17 = YES;
  msg1.boolField19 = YES;
  msg2.boolField19 = YES;
  msg1.boolField21 = YES;
  msg2.boolField21 = YES;
  msg1.boolField23 = YES;
  msg2.boolField23 = YES;
  msg1.boolField25 = YES;
  msg2.boolField25 = YES;
  msg1.boolField27 = YES;
  msg2.boolField27 = YES;
  msg1.boolField29 = YES;
  msg2.boolField29 = YES;
  msg1.boolField31 = YES;
  msg2.boolField31 = YES;

  msg1.boolField32 = YES;
  msg2.boolField32 = YES;

  XCTAssertTrue(msg1 != msg2);  // Different pointers.
  XCTAssertEqual([msg1 hash], [msg2 hash]);
  XCTAssertEqualObjects(msg1, msg2);

  BoolOnlyMessage *msg1Prime = [[msg1 copy] autorelease];
  XCTAssertTrue(msg1Prime != msg1);  // Different pointers.
  XCTAssertEqual([msg1 hash], [msg1Prime hash]);
  XCTAssertEqualObjects(msg1, msg1Prime);

  // Field set in one, but not the other means they don't match (even if
  // set to default value).
  msg1Prime.boolField2 = NO;
  XCTAssertNotEqualObjects(msg1Prime, msg1);
  // And when set to different values.
  msg1.boolField2 = YES;
  XCTAssertNotEqualObjects(msg1Prime, msg1);
  // And then they match again.
  msg1.boolField2 = NO;
  XCTAssertEqualObjects(msg1Prime, msg1);
  XCTAssertEqual([msg1 hash], [msg1Prime hash]);
}

- (void)testCopyingMapFields {
  TestMessageOfMaps *msg = [TestMessageOfMaps message];

  msg.strToStr[@"foo"] = @"bar";

  [msg.strToInt setInt32:1 forKey:@"mumble"];
  [msg.intToStr setObject:@"wee" forKey:42];
  [msg.intToInt setInt32:123 forKey:321];

  [msg.strToBool setBool:YES forKey:@"one"];
  [msg.boolToStr setObject:@"something" forKey:YES];
  [msg.boolToBool setBool:YES forKey:NO];

  [msg.intToBool setBool:YES forKey:13];
  [msg.boolToInt setInt32:111 forKey:NO];

  TestAllTypes *subMsg1 = [TestAllTypes message];
  subMsg1.optionalInt32 = 1;
  TestAllTypes *subMsg2 = [TestAllTypes message];
  subMsg1.optionalInt32 = 2;
  TestAllTypes *subMsg3 = [TestAllTypes message];
  subMsg1.optionalInt32 = 3;

  msg.strToMsg[@"baz"] = subMsg1;
  [msg.intToMsg setObject:subMsg2 forKey:222];
  [msg.boolToMsg setObject:subMsg3 forKey:YES];

  TestMessageOfMaps *msg2 = [[msg copy] autorelease];
  XCTAssertNotNil(msg2);
  XCTAssertEqualObjects(msg2, msg);
  XCTAssertTrue(msg2 != msg);                        // ptr compare
  XCTAssertTrue(msg.strToStr != msg2.strToStr);      // ptr compare
  XCTAssertTrue(msg.intToStr != msg2.intToStr);      // ptr compare
  XCTAssertTrue(msg.intToInt != msg2.intToInt);      // ptr compare
  XCTAssertTrue(msg.strToBool != msg2.strToBool);    // ptr compare
  XCTAssertTrue(msg.boolToStr != msg2.boolToStr);    // ptr compare
  XCTAssertTrue(msg.boolToBool != msg2.boolToBool);  // ptr compare
  XCTAssertTrue(msg.intToBool != msg2.intToBool);    // ptr compare
  XCTAssertTrue(msg.boolToInt != msg2.boolToInt);    // ptr compare
  XCTAssertTrue(msg.strToMsg != msg2.strToMsg);      // ptr compare
  XCTAssertTrue(msg.intToMsg != msg2.intToMsg);      // ptr compare
  XCTAssertTrue(msg.boolToMsg != msg2.boolToMsg);    // ptr compare

  XCTAssertTrue(msg.strToMsg[@"baz"] != msg2.strToMsg[@"baz"]);  // ptr compare
  XCTAssertEqualObjects(msg.strToMsg[@"baz"], msg2.strToMsg[@"baz"]);
  XCTAssertTrue([msg.intToMsg objectForKey:222] !=
                [msg2.intToMsg objectForKey:222]);  // ptr compare
  XCTAssertEqualObjects([msg.intToMsg objectForKey:222], [msg2.intToMsg objectForKey:222]);
  XCTAssertTrue([msg.boolToMsg objectForKey:YES] !=
                [msg2.boolToMsg objectForKey:YES]);  // ptr compare
  XCTAssertEqualObjects([msg.boolToMsg objectForKey:YES], [msg2.boolToMsg objectForKey:YES]);
}

- (void)testPrefixedNames {
  // The fact that this compiles is sufficient as a test.
  // The assertions are just there to avoid "not-used" warnings.

  // Verify that enum types and values get the prefix.
  GPBTESTTestObjcProtoPrefixEnum value = GPBTESTTestObjcProtoPrefixEnum_Value;
  XCTAssertNotEqual(value, 0);

  // Verify that roots get the prefix.
#if !defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBTESTUnittestObjcOptionsRoot *root = nil;
  XCTAssertNil(root);
#endif

  // Verify that messages that don't already have the prefix get a prefix.
  GPBTESTTestObjcProtoPrefixMessage *prefixedMessage = nil;
  XCTAssertNil(prefixedMessage);

  // Verify that messages that already have a prefix aren't prefixed twice.
  GPBTESTTestHasAPrefixMessage *alreadyPrefixedMessage = nil;
  XCTAssertNil(alreadyPrefixedMessage);

  // Verify that enums that already have a prefix aren't prefixed twice.
  GPBTESTTestHasAPrefixEnum prefixedValue = GPBTESTTestHasAPrefixEnum_ValueB;
  XCTAssertNotEqual(prefixedValue, 0);

  // Verify that classes named the same as prefixes are prefixed.
  GPBTESTGPBTEST *prefixMessage = nil;
  XCTAssertNil(prefixMessage);

  // Verify that classes that have the prefix followed by a lowercase
  // letter DO get the prefix.
  GPBTESTGPBTESTshouldGetAPrefixMessage *shouldGetAPrefixMessage = nil;
  XCTAssertNil(shouldGetAPrefixMessage);
}

- (void)testWriteToFullOutputStreamShouldThrow {
  uint8_t buffer[1] = {0};

  // Output stream which can write precisely 1 byte of data before it's full.
  NSOutputStream *output = [[[NSOutputStream alloc] initToBuffer:buffer
                                                        capacity:sizeof(buffer)] autorelease];

  TestAllTypes *message = [TestAllTypes message];
  [message setOptionalInt32:1];
  XCTAssertThrowsSpecificNamed([message writeToOutputStream:output], NSException,
                               GPBCodedOutputStreamException_WriteFailed);
}

- (void)testExtensionValueValidation {
#if defined(DEBUG) && DEBUG
  TestAllExtensions *message = [TestAllExtensions message];

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *msgExt = Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension();
  GPBExtensionDescriptor *enumExt = Objc_Protobuf_Tests_extension_OptionalNestedEnumExtension();
  GPBExtensionDescriptor *repeatedEnumExt =
      Objc_Protobuf_Tests_extension_RepeatedNestedEnumExtension();
#else
  GPBExtensionDescriptor *msgExt = [UnittestRoot optionalNestedMessageExtension];
  GPBExtensionDescriptor *enumExt = [UnittestRoot optionalNestedEnumExtension];
  GPBExtensionDescriptor *repeatedEnumExt = [UnittestRoot repeatedNestedEnumExtension];
#endif

#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *int32Ext = Objc_Protobuf_Tests_extension_OptionalInt32Extension();
  GPBExtensionDescriptor *stringExt = Objc_Protobuf_Tests_extension_OptionalStringExtension();
  GPBExtensionDescriptor *bytesExt = Objc_Protobuf_Tests_extension_OptionalBytesExtension();
#else
  GPBExtensionDescriptor *int32Ext = [UnittestRoot optionalInt32Extension];
  GPBExtensionDescriptor *stringExt = [UnittestRoot optionalStringExtension];
  GPBExtensionDescriptor *bytesExt = [UnittestRoot optionalBytesExtension];
#endif

  // Message extension with wrong type
  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:msgExt value:@5];
      }(),
      NSException, NSInternalInconsistencyException);

  // Enum extension with wrong type
  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:enumExt value:@"Not a number"];
      }(),
      NSException, NSInternalInconsistencyException);

  // Enum extension with invalid enum value (999 is not a valid enum value for the closed
  // TestAllTypes_NestedEnum)
  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:enumExt value:@999];
      }(),
      NSException, NSInternalInconsistencyException);

  // Repeated enum extension with invalid value
  XCTAssertThrowsSpecificNamed(
      ^{
        [message addExtension:repeatedEnumExt value:@999];
      }(),
      NSException, NSInternalInconsistencyException);

  // Setting invalid value by index in repeated enum extension
  [message addExtension:repeatedEnumExt value:@(TestAllTypes_NestedEnum_Foo)];
  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:repeatedEnumExt index:0 value:@999];
      }(),
      NSException, NSInternalInconsistencyException);

  // Primitive extension with wrong type
  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:int32Ext value:@"Not a number"];
      }(),
      NSException, NSInternalInconsistencyException);

  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:stringExt value:@5];
      }(),
      NSException, NSInternalInconsistencyException);

  XCTAssertThrowsSpecificNamed(
      ^{
        [message setExtension:bytesExt value:@"Not NSData"];
      }(),
      NSException, NSInternalInconsistencyException);

  // Valid values should not throw
  XCTAssertNoThrow([message setExtension:msgExt value:[TestAllTypes_NestedMessage message]]);
  XCTAssertNoThrow([message setExtension:enumExt value:@(TestAllTypes_NestedEnum_Foo)]);
  XCTAssertNoThrow([message setExtension:int32Ext value:@5]);
  XCTAssertNoThrow([message setExtension:stringExt value:@"foo"]);
  XCTAssertNoThrow([message setExtension:bytesExt value:[NSData data]]);
#endif
}

@end
