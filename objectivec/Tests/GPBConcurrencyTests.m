// Protocol Buffers - Google's data interchange format
// Copyright 2014 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import "GPBTestUtilities.h"

#import "objectivec/Tests/MapUnittest.pbobjc.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestObjc.pbobjc.h"

static const int kNumThreads = 100;
static const int kNumMessages = 100;

// NOTE: Most of these tests don't "fail" in the sense that the XCTAsserts
// trip.  Rather, the asserts simply exercise the apis, and if there is
// a concurancy issue, the NSAsserts in the runtime code fire and/or the
// code just crashes outright.

@interface ConcurrencyTests : GPBTestCase
@end

@implementation ConcurrencyTests

- (NSArray *)createThreadsWithSelector:(SEL)selector object:(id)object {
  NSMutableArray *array = [NSMutableArray array];
  for (NSUInteger i = 0; i < kNumThreads; i++) {
    NSThread *thread = [[NSThread alloc] initWithTarget:self selector:selector object:object];
    [array addObject:thread];
    [thread release];
  }
  return array;
}

- (NSArray *)createMessagesWithType:(Class)msgType {
  NSMutableArray *array = [NSMutableArray array];
  for (NSUInteger i = 0; i < kNumMessages; i++) {
    [array addObject:[msgType message]];
  }
  return array;
}

- (void)startThreads:(NSArray *)threads {
  for (NSThread *thread in threads) {
    [thread start];
  }
}

- (void)joinThreads:(NSArray *)threads {
  for (NSThread *thread in threads) {
    while (![thread isFinished]);
  }
}

- (void)readForeignMessage:(NSArray *)messages {
  for (NSUInteger i = 0; i < 10; i++) {
    for (TestAllTypes *message in messages) {
      XCTAssertEqual(message.optionalForeignMessage.c, 0);
    }
  }
}

- (void)testConcurrentReadOfUnsetMessageField {
  NSArray *messages = [self createMessagesWithType:[TestAllTypes class]];
  NSArray *threads = [self createThreadsWithSelector:@selector(readForeignMessage:)
                                              object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
  for (TestAllTypes *message in messages) {
    XCTAssertFalse(message.hasOptionalForeignMessage);
  }
}

- (void)readRepeatedInt32:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    for (TestAllTypes *message in messages) {
      XCTAssertEqual([message.repeatedInt32Array count], (NSUInteger)0);
    }
  }
}

- (void)testConcurrentReadOfUnsetRepeatedIntField {
  NSArray *messages = [self createMessagesWithType:[TestAllTypes class]];
  NSArray *threads = [self createThreadsWithSelector:@selector(readRepeatedInt32:) object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
  for (TestAllTypes *message in messages) {
    XCTAssertEqual([message.repeatedInt32Array count], (NSUInteger)0);
  }
}

- (void)readRepeatedString:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    for (TestAllTypes *message in messages) {
      XCTAssertEqual([message.repeatedStringArray count], (NSUInteger)0);
    }
  }
}

- (void)testConcurrentReadOfUnsetRepeatedStringField {
  NSArray *messages = [self createMessagesWithType:[TestAllTypes class]];
  NSArray *threads = [self createThreadsWithSelector:@selector(readRepeatedString:)
                                              object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
  for (TestAllTypes *message in messages) {
    XCTAssertEqual([message.repeatedStringArray count], (NSUInteger)0);
  }
}

- (void)readInt32Int32Map:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    for (TestRecursiveMessageWithRepeatedField *message in messages) {
      XCTAssertEqual([message.iToI count], (NSUInteger)0);
    }
  }
}

- (void)testConcurrentReadOfUnsetInt32Int32MapField {
  NSArray *messages = [self createMessagesWithType:[TestRecursiveMessageWithRepeatedField class]];
  NSArray *threads = [self createThreadsWithSelector:@selector(readInt32Int32Map:) object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
  for (TestRecursiveMessageWithRepeatedField *message in messages) {
    XCTAssertEqual([message.iToI count], (NSUInteger)0);
  }
}

- (void)readStringStringMap:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    for (TestRecursiveMessageWithRepeatedField *message in messages) {
      XCTAssertEqual([message.strToStr count], (NSUInteger)0);
    }
  }
}

- (void)testConcurrentReadOfUnsetStringStringMapField {
  NSArray *messages = [self createMessagesWithType:[TestRecursiveMessageWithRepeatedField class]];
  NSArray *threads = [self createThreadsWithSelector:@selector(readStringStringMap:)
                                              object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
  for (TestRecursiveMessageWithRepeatedField *message in messages) {
    XCTAssertEqual([message.strToStr count], (NSUInteger)0);
  }
}

- (void)readOptionalForeignMessageExtension:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    for (TestAllExtensions *message in messages) {
      ForeignMessage *foreign =
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
          [message getExtension:Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension()];
#else
          [message getExtension:[UnittestRoot optionalForeignMessageExtension]];
#endif
      XCTAssertEqual(foreign.c, 0);
    }
  }
}

- (void)testConcurrentReadOfUnsetExtensionField {
  NSArray *messages = [self createMessagesWithType:[TestAllExtensions class]];
  SEL sel = @selector(readOptionalForeignMessageExtension:);
  NSArray *threads = [self createThreadsWithSelector:sel object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  GPBExtensionDescriptor *extension =
      Objc_Protobuf_Tests_extension_OptionalForeignMessageExtension();
#else
  GPBExtensionDescriptor *extension = [UnittestRoot optionalForeignMessageExtension];
#endif
  for (TestAllExtensions *message in messages) {
    XCTAssertFalse([message hasExtension:extension]);
  }
}

- (void)copyRecursiveMessages:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    @autoreleasepool {
      for (TestRecursiveMessageWithRepeatedField *message in messages) {
        TestRecursiveMessageWithRepeatedField *copy = [message copy];
        XCTAssertNotNil(copy);
        [copy release];
      }
    }
  }
}

- (void)readAllUnsetFieldsOfRecursiveMessages:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    @autoreleasepool {
      for (TestRecursiveMessageWithRepeatedField *message in messages) {
        XCTAssertFalse(message.a.hasA);
        XCTAssertEqual(message.iArray.count, (NSUInteger)0);
        XCTAssertEqual(message.strArray.count, (NSUInteger)0);
        XCTAssertEqual(message.iToI.count, (NSUInteger)0);
        XCTAssertEqual(message.strToStr.count, (NSUInteger)0);
      }
    }
  }
}

- (void)testConcurrentCopyAndReadOfUnsetFields {
  NSArray *messages = [self createMessagesWithType:[TestRecursiveMessageWithRepeatedField class]];
  NSMutableArray *threads = [NSMutableArray array];
  for (NSUInteger i = 0; i < kNumThreads / 2; i++) {
    NSThread *copyThread = [[NSThread alloc] initWithTarget:self
                                                   selector:@selector(copyRecursiveMessages:)
                                                     object:messages];
    NSThread *readThread =
        [[NSThread alloc] initWithTarget:self
                                selector:@selector(readAllUnsetFieldsOfRecursiveMessages:)
                                  object:messages];
    [threads addObject:copyThread];
    [threads addObject:readThread];
    [copyThread release];
    [readThread release];
  }
  [self startThreads:threads];
  [self joinThreads:threads];

  for (TestRecursiveMessageWithRepeatedField *message in messages) {
    XCTAssertFalse(message.hasA);
    XCTAssertEqual(message.a.retainCount, (NSUInteger)1);
    XCTAssertEqual(message.iArray.retainCount, (NSUInteger)1);
    XCTAssertEqual(message.strArray.retainCount, (NSUInteger)1);
    XCTAssertEqual(message.iToI.retainCount, (NSUInteger)1);
    XCTAssertEqual(message.strToStr.retainCount, (NSUInteger)1);
  }
}

- (void)readEmptyAutocreatedStringMaps:(NSArray *)messages {
  for (int i = 0; i < 10; i++) {
    @autoreleasepool {
      for (TestMap *message in messages) {
        XCTAssertEqual([message serializedSize], (size_t)0);
        XCTAssertEqual([[message data] length], (NSUInteger)0);
        XCTAssertTrue(message.initialized);
        XCTAssertNil([[message.mapStringString keyEnumerator] nextObject]);
        XCTAssertNil([[message.mapStringForeignMessage objectEnumerator] nextObject]);
        XCTAssertEqual(message.mapStringString.count, (NSUInteger)0);
      }
    }
  }
}

- (void)testConcurrentReadOfEmptyAutocreatedStringMap {
  NSArray *messages = [self createMessagesWithType:[TestMap class]];
  for (TestMap *message in messages) {
    // Pre-populate unset autocreated string-keyed dictionaries so concurrent
    // read paths exercise GPBAutocreatedDictionary directly.
    XCTAssertEqual(message.mapStringString.count, (NSUInteger)0);
    XCTAssertEqual(message.mapStringForeignMessage.count, (NSUInteger)0);
  }
  NSArray *threads = [self createThreadsWithSelector:@selector(readEmptyAutocreatedStringMaps:)
                                              object:messages];
  [self startThreads:threads];
  [self joinThreads:threads];

  for (TestMap *message in messages) {
    XCTAssertEqual(message.mapStringString.retainCount, (NSUInteger)1);
    XCTAssertEqual(message.mapStringForeignMessage.retainCount, (NSUInteger)1);
  }
}

@end
