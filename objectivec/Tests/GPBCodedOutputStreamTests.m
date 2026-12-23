// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import "GPBCodedInputStream.h"
#import "GPBCodedOutputStream.h"
#import "GPBCodedOutputStream_PackagePrivate.h"
#import "GPBTestUtilities.h"
#import "GPBUtilities.h"
#import "GPBUtilities_PackagePrivate.h"
#import "objectivec/Tests/Unittest.pbobjc.h"

@interface GPBCodedOutputStream (InternalMethods)
// Declared in the .m file, expose for testing.
- (instancetype)initWithOutputStream:(NSOutputStream*)output data:(NSMutableData*)data;
@end

@interface GPBCodedOutputStream (Helper)
+ (instancetype)streamWithOutputStream:(NSOutputStream*)output bufferSize:(size_t)bufferSize;
@end

@implementation GPBCodedOutputStream (Helper)
+ (instancetype)streamWithOutputStream:(NSOutputStream*)output bufferSize:(size_t)bufferSize {
  NSMutableData* data = [NSMutableData dataWithLength:bufferSize];
  return [[[self alloc] initWithOutputStream:output data:data] autorelease];
}
@end

// Custom NSString subclass to exercise fast-path getBytes: failure and slow-path
// dataUsingEncoding: failure / length mismatch in -writeStringNoTag:.
@interface GPBTestFailingUTF8String : NSString
@property(nonatomic, assign) NSUInteger reportedUTF8Length;
@property(nonatomic, assign) BOOL failGetBytes;
@property(nonatomic, assign) NSUInteger wrongUsedLength;
@property(nonatomic, retain) NSData* customData;
- (instancetype)initWithBacking:(NSString*)backing;
@end

@implementation GPBTestFailingUTF8String {
  NSString* _backing;
}

@synthesize reportedUTF8Length = _reportedUTF8Length;
@synthesize failGetBytes = _failGetBytes;
@synthesize wrongUsedLength = _wrongUsedLength;
@synthesize customData = _customData;

- (instancetype)initWithBacking:(NSString*)backing {
  self = [super init];
  if (self) {
    _backing = [backing copy];
  }
  return self;
}

- (void)dealloc {
  [_backing release];
  [_customData release];
  [super dealloc];
}

- (NSUInteger)length {
  return _backing.length;
}

- (unichar)characterAtIndex:(NSUInteger)index {
  return [_backing characterAtIndex:index];
}

- (NSUInteger)lengthOfBytesUsingEncoding:(NSStringEncoding)enc {
  if (enc == NSUTF8StringEncoding && _reportedUTF8Length > 0) {
    return _reportedUTF8Length;
  }
  return [_backing lengthOfBytesUsingEncoding:enc];
}

- (BOOL)getBytes:(void*)buffer
         maxLength:(NSUInteger)maxBufferCount
        usedLength:(NSUInteger*)usedBufferCount
          encoding:(NSStringEncoding)encoding
           options:(NSStringEncodingConversionOptions)options
             range:(NSRange)range
    remainingRange:(NSRangePointer)leftover {
  if (_failGetBytes) {
    return NO;
  }
  if (_wrongUsedLength > 0) {
    if (usedBufferCount) {
      *usedBufferCount = _wrongUsedLength;
    }
    return YES;
  }
  return [_backing getBytes:buffer
                  maxLength:maxBufferCount
                 usedLength:usedBufferCount
                   encoding:encoding
                    options:options
                      range:range
             remainingRange:leftover];
}

- (NSData*)dataUsingEncoding:(NSStringEncoding)encoding {
  if (encoding == NSUTF8StringEncoding) {
    return _customData;
  }
  return [_backing dataUsingEncoding:encoding];
}

@end

@interface CodedOutputStreamTests : GPBTestCase
@end

@implementation CodedOutputStreamTests

- (NSData*)bytes_with_sentinel:(int32_t)unused, ... {
  va_list list;
  va_start(list, unused);

  NSMutableData* values = [NSMutableData dataWithCapacity:0];
  int32_t i;

  while ((i = va_arg(list, int32_t)) != 256) {
    NSAssert(i >= 0 && i < 256, @"");
    uint8_t u = (uint8_t)i;
    [values appendBytes:&u length:1];
  }

  va_end(list);

  return values;
}

#define bytes(...) [self bytes_with_sentinel:0, __VA_ARGS__, 256]

- (void)assertWriteLittleEndian32:(NSData*)data value:(int32_t)value {
  NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
  GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput];
  [output writeRawLittleEndian32:(int32_t)value];
  XCTAssertEqual(output.bytesWritten, data.length);
  [output flush];
  XCTAssertEqual(output.bytesWritten, data.length);

  NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
  XCTAssertEqualObjects(data, actual);

  // Try different block sizes.
  for (int blockSize = 1; blockSize <= 16; blockSize *= 2) {
    rawOutput = [NSOutputStream outputStreamToMemory];
    output = [GPBCodedOutputStream streamWithOutputStream:rawOutput bufferSize:blockSize];
    [output writeRawLittleEndian32:(int32_t)value];
    XCTAssertEqual(output.bytesWritten, data.length);
    [output flush];
    XCTAssertEqual(output.bytesWritten, data.length);

    actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(data, actual);
  }
}

- (void)assertWriteLittleEndian64:(NSData*)data value:(int64_t)value {
  NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
  GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput];
  [output writeRawLittleEndian64:value];
  XCTAssertEqual(output.bytesWritten, data.length);
  [output flush];
  XCTAssertEqual(output.bytesWritten, data.length);

  NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
  XCTAssertEqualObjects(data, actual);

  // Try different block sizes.
  for (int blockSize = 1; blockSize <= 16; blockSize *= 2) {
    rawOutput = [NSOutputStream outputStreamToMemory];
    output = [GPBCodedOutputStream streamWithOutputStream:rawOutput bufferSize:blockSize];
    [output writeRawLittleEndian64:value];
    XCTAssertEqual(output.bytesWritten, data.length);
    [output flush];
    XCTAssertEqual(output.bytesWritten, data.length);

    actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(data, actual);
  }
}

- (void)assertWriteVarint:(NSData*)data value:(int64_t)value {
  // Only do 32-bit write if the value fits in 32 bits.
  if (GPBLogicalRightShift64(value, 32) == 0) {
    NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput];
    [output writeRawVarint32:(int32_t)value];
    XCTAssertEqual(output.bytesWritten, data.length);
    [output flush];
    XCTAssertEqual(output.bytesWritten, data.length);

    NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(data, actual);

    // Also try computing size.
    XCTAssertEqual(GPBComputeRawVarint32Size((int32_t)value), (size_t)data.length);
    XCTAssertEqual(GPBComputeSizeTSizeAsInt32NoTag((size_t)value), (size_t)data.length);
  }

  {
    NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput];
    [output writeRawVarint64:value];
    XCTAssertEqual(output.bytesWritten, data.length);
    [output flush];
    XCTAssertEqual(output.bytesWritten, data.length);

    NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(data, actual);

    // Also try computing size.
    XCTAssertEqual(GPBComputeRawVarint64Size(value), (size_t)data.length);
  }

  // Try different block sizes.
  for (int blockSize = 1; blockSize <= 16; blockSize *= 2) {
    // Only do 32-bit write if the value fits in 32 bits.
    if (GPBLogicalRightShift64(value, 32) == 0) {
      NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
      GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput
                                                                       bufferSize:blockSize];

      [output writeRawVarint32:(int32_t)value];
      XCTAssertEqual(output.bytesWritten, data.length);
      [output flush];
      XCTAssertEqual(output.bytesWritten, data.length);

      NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
      XCTAssertEqualObjects(data, actual);
    }

    {
      NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
      GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput
                                                                       bufferSize:blockSize];

      [output writeRawVarint64:value];
      XCTAssertEqual(output.bytesWritten, data.length);
      [output flush];
      XCTAssertEqual(output.bytesWritten, data.length);

      NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
      XCTAssertEqualObjects(data, actual);
    }
  }
}

- (void)assertWriteStringNoTag:(NSData*)data
                         value:(NSString*)value
                       context:(NSString*)contextMessage {
  NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
  GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput];
  [output writeStringNoTag:value];
  XCTAssertEqual(output.bytesWritten, data.length);
  [output flush];
  XCTAssertEqual(output.bytesWritten, data.length);

  NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
  XCTAssertEqualObjects(data, actual, @"%@", contextMessage);

  // Try different block sizes.
  for (int blockSize = 1; blockSize <= 16; blockSize *= 2) {
    rawOutput = [NSOutputStream outputStreamToMemory];
    output = [GPBCodedOutputStream streamWithOutputStream:rawOutput bufferSize:blockSize];
    [output writeStringNoTag:value];
    XCTAssertEqual(output.bytesWritten, data.length);
    [output flush];
    XCTAssertEqual(output.bytesWritten, data.length);

    actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(data, actual, @"%@", contextMessage);
  }
}

- (void)testWriteVarint1 {
  [self assertWriteVarint:bytes(0x00) value:0];
}

- (void)testWriteVarint2 {
  [self assertWriteVarint:bytes(0x01) value:1];
}

- (void)testWriteVarint3 {
  [self assertWriteVarint:bytes(0x7f) value:127];
}

- (void)testWriteVarint4 {
  // 14882
  [self assertWriteVarint:bytes(0xa2, 0x74) value:(0x22 << 0) | (0x74 << 7)];
}

- (void)testWriteVarint5 {
  // The sign/nosign distinction is done here because normally varints are
  // around 64bit values, but for some cases a 32bit value is forced with
  // with the sign bit (tags, uint32, etc.)

  // 1887747006 (no sign bit)
  [self assertWriteVarint:bytes(0xbe, 0xf7, 0x92, 0x84, 0x07)
                    value:(0x3e << 0) | (0x77 << 7) | (0x12 << 14) | (0x04 << 21) | (0x07LL << 28)];
  // 2961488830 (sign bit)
  [self assertWriteVarint:bytes(0xbe, 0xf7, 0x92, 0x84, 0x0b)
                    value:(0x3e << 0) | (0x77 << 7) | (0x12 << 14) | (0x04 << 21) | (0x0bLL << 28)];
}

- (void)testWriteVarint6 {
  // 64-bit
  // 7256456126
  [self assertWriteVarint:bytes(0xbe, 0xf7, 0x92, 0x84, 0x1b)
                    value:(0x3e << 0) | (0x77 << 7) | (0x12 << 14) | (0x04 << 21) | (0x1bLL << 28)];
}

- (void)testWriteVarint7 {
  // 41256202580718336
  [self assertWriteVarint:bytes(0x80, 0xe6, 0xeb, 0x9c, 0xc3, 0xc9, 0xa4, 0x49)
                    value:(0x00 << 0) | (0x66 << 7) | (0x6b << 14) | (0x1c << 21) | (0x43LL << 28) |
                          (0x49LL << 35) | (0x24LL << 42) | (0x49LL << 49)];
}

- (void)testWriteVarint8 {
  // 11964378330978735131
  [self assertWriteVarint:bytes(0x9b, 0xa8, 0xf9, 0xc2, 0xbb, 0xd6, 0x80, 0x85, 0xa6, 0x01)
                    value:(0x1b << 0) | (0x28 << 7) | (0x79 << 14) | (0x42 << 21) | (0x3bLL << 28) |
                          (0x56LL << 35) | (0x00LL << 42) | (0x05LL << 49) | (0x26LL << 56) |
                          (0x01ULL << 63)];
}

- (void)testWriteLittleEndian {
  [self assertWriteLittleEndian32:bytes(0x78, 0x56, 0x34, 0x12) value:0x12345678];
  [self assertWriteLittleEndian32:bytes(0xf0, 0xde, 0xbc, 0x9a) value:0x9abcdef0];

  [self assertWriteLittleEndian64:bytes(0xf0, 0xde, 0xbc, 0x9a, 0x78, 0x56, 0x34, 0x12)
                            value:0x123456789abcdef0LL];
  [self assertWriteLittleEndian64:bytes(0x78, 0x56, 0x34, 0x12, 0xf0, 0xde, 0xbc, 0x9a)
                            value:0x9abcdef012345678LL];
}

- (void)testEncodeZigZag {
  XCTAssertEqual(0U, GPBEncodeZigZag32(0));
  XCTAssertEqual(1U, GPBEncodeZigZag32(-1));
  XCTAssertEqual(2U, GPBEncodeZigZag32(1));
  XCTAssertEqual(3U, GPBEncodeZigZag32(-2));
  XCTAssertEqual(0x7FFFFFFEU, GPBEncodeZigZag32(0x3FFFFFFF));
  XCTAssertEqual(0x7FFFFFFFU, GPBEncodeZigZag32(0xC0000000));
  XCTAssertEqual(0xFFFFFFFEU, GPBEncodeZigZag32(0x7FFFFFFF));
  XCTAssertEqual(0xFFFFFFFFU, GPBEncodeZigZag32(0x80000000));

  XCTAssertEqual(0ULL, GPBEncodeZigZag64(0));
  XCTAssertEqual(1ULL, GPBEncodeZigZag64(-1));
  XCTAssertEqual(2ULL, GPBEncodeZigZag64(1));
  XCTAssertEqual(3ULL, GPBEncodeZigZag64(-2));
  XCTAssertEqual(0x000000007FFFFFFEULL, GPBEncodeZigZag64(0x000000003FFFFFFFLL));
  XCTAssertEqual(0x000000007FFFFFFFULL, GPBEncodeZigZag64(0xFFFFFFFFC0000000LL));
  XCTAssertEqual(0x00000000FFFFFFFEULL, GPBEncodeZigZag64(0x000000007FFFFFFFLL));
  XCTAssertEqual(0x00000000FFFFFFFFULL, GPBEncodeZigZag64(0xFFFFFFFF80000000LL));
  XCTAssertEqual(0xFFFFFFFFFFFFFFFEULL, GPBEncodeZigZag64(0x7FFFFFFFFFFFFFFFLL));
  XCTAssertEqual(0xFFFFFFFFFFFFFFFFULL, GPBEncodeZigZag64(0x8000000000000000LL));

  // Some easier-to-verify round-trip tests.  The inputs (other than 0, 1, -1)
  // were chosen semi-randomly via keyboard bashing.
  XCTAssertEqual(0U, GPBEncodeZigZag32(GPBDecodeZigZag32(0)));
  XCTAssertEqual(1U, GPBEncodeZigZag32(GPBDecodeZigZag32(1)));
  XCTAssertEqual(-1U, GPBEncodeZigZag32(GPBDecodeZigZag32(-1)));
  XCTAssertEqual(14927U, GPBEncodeZigZag32(GPBDecodeZigZag32(14927)));
  XCTAssertEqual(-3612U, GPBEncodeZigZag32(GPBDecodeZigZag32(-3612)));

  XCTAssertEqual(0ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(0)));
  XCTAssertEqual(1ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(1)));
  XCTAssertEqual(-1ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(-1)));
  XCTAssertEqual(14927ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(14927)));
  XCTAssertEqual(-3612ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(-3612)));

  XCTAssertEqual(856912304801416ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(856912304801416LL)));
  XCTAssertEqual(-75123905439571256ULL, GPBEncodeZigZag64(GPBDecodeZigZag64(-75123905439571256LL)));
}

- (void)testWriteWholeMessage {
  // Not kGPBDefaultRepeatCount because we are comparing to a golden master file
  // that was generated with 2.
  TestAllTypes* message = [self allSetRepeatedCount:2];

  NSData* rawBytes = message.data;
  NSData* goldenData = [self getDataFileNamed:@"golden_message" dataToWrite:rawBytes];
  XCTAssertEqualObjects(rawBytes, goldenData);

  // Try different block sizes.
  for (int blockSize = 1; blockSize < 256; blockSize *= 2) {
    NSOutputStream* rawOutput = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* output = [GPBCodedOutputStream streamWithOutputStream:rawOutput
                                                                     bufferSize:blockSize];
    [message writeToCodedOutputStream:output];
    [output flush];

    NSData* actual = [rawOutput propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqualObjects(rawBytes, actual);
  }

  // Not kGPBDefaultRepeatCount because we are comparing to a golden master file
  // that was generated with 2.
  TestAllExtensions* extensions = [self allExtensionsSetRepeatedCount:2];
  rawBytes = extensions.data;
  goldenData = [self getDataFileNamed:@"golden_packed_fields_message" dataToWrite:rawBytes];
  XCTAssertEqualObjects(rawBytes, goldenData);
}

- (void)testCFStringGetCStringPtrAndStringsWithNullChars {
  // This test exists to verify that CFStrings with embedded NULLs still expose
  // their raw buffer if they are backed by UTF8 storage. If this fails, the
  // quick/direct access paths in GPBCodedOutputStream that depend on
  // CFStringGetCStringPtr need to be re-evaluated (maybe just removed).
  // And yes, we do get NULLs in strings from some servers.

  char zeroTest[] = "\0Test\0String";
  // Note: there is a \0 at the end of this since it is a c-string.
  NSString* asNSString = [[NSString alloc] initWithBytes:zeroTest
                                                  length:sizeof(zeroTest)
                                                encoding:NSUTF8StringEncoding];
  const char* cString = CFStringGetCStringPtr((CFStringRef)asNSString, kCFStringEncodingUTF8);
  XCTAssertTrue(cString != NULL);
  // Again, if the above assert fails, then it means NSString no longer exposes
  // the raw utf8 storage of a string created from utf8 input, so the code using
  // CFStringGetCStringPtr in GPBCodedOutputStream will still work (it will take
  // a different code path); but the optimizations for when
  // CFStringGetCStringPtr does work could possibly go away.

  XCTAssertEqual(sizeof(zeroTest), [asNSString lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
  XCTAssertTrue(0 == memcmp(cString, zeroTest, sizeof(zeroTest)));
  [asNSString release];
}

- (void)testWriteStringsWithZeroChar {
  // Unicode allows `\0` as a character, and NSString is a class cluster, so
  // there are a few different classes that could end up behind a given string.
  // Historically, we've seen differences based on constant strings in code and
  // strings built via the NSString apis. So this round trips them to ensure
  // they are acting as expected.

  NSArray<NSString*>* strs = @[
    @"\0at start",
    @"in\0middle",
    @"at end\0",
  ];
  int i = 0;
  for (NSString* str in strs) {
    NSData* asUTF8 = [str dataUsingEncoding:NSUTF8StringEncoding];
    NSMutableData* expected = [NSMutableData data];
    uint8_t lengthByte = (uint8_t)asUTF8.length;
    [expected appendBytes:&lengthByte length:1];
    [expected appendData:asUTF8];

    NSString* context = [NSString stringWithFormat:@"Loop %d - Literal", i];
    [self assertWriteStringNoTag:expected value:str context:context];

    // Force a new string to be built which gets a different class from the
    // NSString class cluster than the literal did.
    NSString* str2 = [NSString stringWithFormat:@"%@", str];
    context = [NSString stringWithFormat:@"Loop %d - Built", i];
    [self assertWriteStringNoTag:expected value:str2 context:context];

    ++i;
  }
}

- (void)testThatItThrowsWhenWriteRawPtrFails {
  const char* cString = "some test data to write";

  // Make an outputString that won't be long enough for the data so the stream will
  // eventually fail the write.
  uint8_t buffer[2] = {0, 0};
  NSOutputStream* output = [[[NSOutputStream alloc] initToBuffer:buffer
                                                        capacity:sizeof(buffer)] autorelease];

  // Use a tiny buffers so `writeRawPtr:offset:length:` will eventaully write directly.
  GPBCodedOutputStream* codedOutput = [GPBCodedOutputStream streamWithOutputStream:output
                                                                        bufferSize:1];

  XCTAssertThrowsSpecificNamed([codedOutput writeRawPtr:cString offset:0 length:strlen(cString)],
                               NSException, GPBCodedOutputStreamException_WriteFailed);
}

- (void)testThatDeallocNeverThrows {
  // Output stream which can write precisely 1 byte of data before it is full.
  uint8_t buffer[1] = {0};
  NSOutputStream* output = [[[NSOutputStream alloc] initToBuffer:buffer
                                                        capacity:sizeof(buffer)] autorelease];
  GPBCodedOutputStream* codedOutput = [[GPBCodedOutputStream alloc] initWithOutputStream:output];

  // First byte and flush (filling it)
  [codedOutput writeRawByte:0x23];
  [codedOutput flush];

  // One more byte will fail on flush due to lack of space in the stream.
  [codedOutput writeRawByte:0x42];
  XCTAssertThrowsSpecificNamed([codedOutput flush], NSException,
                               GPBCodedOutputStreamException_WriteFailed);

  // -dealloc must not throw when it flushes, even if a previous flush failed.
  XCTAssertNoThrow([codedOutput release]);
}

- (void)testWriteStringRejectsInvalidUTF16Surrogates {
  const unichar kLoneHigh[] = {0xD800};
  const unichar kLoneHighMax[] = {0xDBFF};
  const unichar kLoneLow[] = {0xDC00};
  const unichar kLoneLowMax[] = {0xDFFF};
  const unichar kReversedPair[] = {0xDC00, 0xD800};
  const unichar kMixedSurrogate[] = {'h', 'e', 'l', 'l', 'o', 0xD800, 'w', 'o', 'r', 'l', 'd'};
  const unichar kHighBeforeValidPair[] = {0xD800, 0xD83D, 0xDE00};

  NSMutableString* longWithSurrogate = [NSMutableString stringWithCapacity:5000];
  for (int i = 0; i < 500; ++i) {
    [longWithSurrogate appendString:@"0123456789"];
  }
  [longWithSurrogate appendString:[NSString stringWithCharacters:kLoneHigh length:1]];

  NSArray<NSString*>* invalidStrings = @[
    [NSString stringWithCharacters:kLoneHigh length:1],
    [NSString stringWithCharacters:kLoneHighMax length:1],
    [NSString stringWithCharacters:kLoneLow length:1],
    [NSString stringWithCharacters:kLoneLowMax length:1],
    [NSString stringWithCharacters:kReversedPair length:2],
    [NSString stringWithCharacters:kMixedSurrogate length:11],
    [NSString stringWithCharacters:kHighBeforeValidPair length:3],
    longWithSurrogate,
  ];

  for (NSString* bad in invalidStrings) {
    NSMutableData* buffer = [NSMutableData dataWithLength:64];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buffer];
    XCTAssertThrowsSpecificNamed([stream writeStringNoTag:bad], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
    XCTAssertEqual([stream bytesWritten], (size_t)0);
  }

  // Valid Unicode edge cases (empty, embedded NUL, valid surrogate pair, U+FFFF, and a long
  // non-ASCII string exceeding PAGE_SIZE) must still serialize cleanly across both the fast
  // in-buffer path and the NSOutputStream slow path.
  const unichar kValidPair[] = {0xD83D, 0xDE00};  // U+1F600
  const unichar kNonChar[] = {0xFFFF};
  NSMutableString* longValid = [NSMutableString stringWithCapacity:6000];
  NSString* emoji = [NSString stringWithCharacters:kValidPair length:2];
  for (int i = 0; i < 1500; ++i) {
    [longValid appendString:emoji];
  }
  NSArray<NSString*>* validStrings = @[
    @"",
    [NSString stringWithCharacters:(const unichar[]){0x0000} length:1],
    emoji,
    [NSString stringWithCharacters:kNonChar length:1],
    longValid,
  ];
  for (NSString* good in validStrings) {
    NSData* expectedUTF8 = [good dataUsingEncoding:NSUTF8StringEncoding];
    XCTAssertNotNil(expectedUTF8);
    size_t expectedSize = GPBComputeStringSizeNoTag(good);
    size_t lengthPrefixSize = GPBComputeRawVarint32SizeForInteger(expectedUTF8.length);
    XCTAssertEqual(expectedSize, lengthPrefixSize + expectedUTF8.length);

    // Fast path (single NSMutableData buffer with enough space).
    NSMutableData* buffer = [NSMutableData dataWithLength:expectedSize];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buffer];
    XCTAssertNoThrow([stream writeStringNoTag:good]);
    XCTAssertEqual([stream bytesWritten], expectedSize);
    XCTAssertEqualObjects(
        [buffer subdataWithRange:NSMakeRange(lengthPrefixSize, expectedUTF8.length)], expectedUTF8);

    // Slow path (NSOutputStream with a small buffer so longValid exceeds bufferBytesLeft).
    NSOutputStream* outStream = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* slowStream =
        [[GPBCodedOutputStream alloc] initWithOutputStream:outStream
                                                      data:[NSMutableData dataWithLength:8]];
    XCTAssertNoThrow([slowStream writeStringNoTag:good]);
    [slowStream flush];
    XCTAssertEqual([slowStream bytesWritten], expectedSize);
    NSData* slowBytes = [outStream propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
    XCTAssertEqual(slowBytes.length, expectedSize);
    XCTAssertEqualObjects(
        [slowBytes subdataWithRange:NSMakeRange(lengthPrefixSize, expectedUTF8.length)],
        expectedUTF8);
    [slowStream release];
  }

  // nil string remains backward-compatible and writes length 0 without throwing.
  {
    NSMutableData* buffer = [NSMutableData dataWithLength:4];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buffer];
    NSString* nilStr = nil;
    XCTAssertNoThrow([stream writeStringNoTag:nilStr]);
    XCTAssertEqual([stream bytesWritten], (size_t)1);
    XCTAssertEqual(((const uint8_t*)buffer.bytes)[0], (uint8_t)0);
  }
}

- (void)testWriteStringRejectsGetBytesAndDataUsingEncodingFailures {
  // Fast path (bufferBytesLeft >= length): getBytes: returns NO.
  {
    GPBTestFailingUTF8String* str =
        [[[GPBTestFailingUTF8String alloc] initWithBacking:@"hello"] autorelease];
    str.reportedUTF8Length = 5;
    str.failGetBytes = YES;

    NSMutableData* buffer = [NSMutableData dataWithLength:32];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buffer];
    XCTAssertThrowsSpecificNamed([stream writeStringNoTag:str], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
  }

  // Fast path (bufferBytesLeft >= length): getBytes: reports mismatched usedLength.
  {
    GPBTestFailingUTF8String* str =
        [[[GPBTestFailingUTF8String alloc] initWithBacking:@"hello"] autorelease];
    str.reportedUTF8Length = 5;
    str.wrongUsedLength = 3;

    NSMutableData* buffer = [NSMutableData dataWithLength:32];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buffer];
    XCTAssertThrowsSpecificNamed([stream writeStringNoTag:str], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
  }

  // Slow path (bufferBytesLeft < length): dataUsingEncoding: returns nil.
  {
    GPBTestFailingUTF8String* str =
        [[[GPBTestFailingUTF8String alloc] initWithBacking:@"hello world"] autorelease];
    str.reportedUTF8Length = 11;
    str.customData = nil;

    NSOutputStream* output = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* stream =
        [[GPBCodedOutputStream alloc] initWithOutputStream:output
                                                      data:[NSMutableData dataWithLength:4]];
    XCTAssertThrowsSpecificNamed([stream writeStringNoTag:str], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
    [stream release];
  }

  // Slow path (bufferBytesLeft < length): dataUsingEncoding: returns mismatched length.
  {
    GPBTestFailingUTF8String* str =
        [[[GPBTestFailingUTF8String alloc] initWithBacking:@"hello world"] autorelease];
    str.reportedUTF8Length = 11;
    str.customData = [@"hi" dataUsingEncoding:NSUTF8StringEncoding];

    NSOutputStream* output = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* stream =
        [[GPBCodedOutputStream alloc] initWithOutputStream:output
                                                      data:[NSMutableData dataWithLength:4]];
    XCTAssertThrowsSpecificNamed([stream writeStringNoTag:str], NSException,
                                 GPBCodedOutputStreamException_WriteFailed);
    [stream release];
  }
}

- (void)testPackedFixedWidthArrays {
  const uint32_t kPackedTag = GPBWireFormatMakeTag(1, GPBWireFormatLengthDelimited);

  // Empty and nil arrays write nothing when packed.
  {
    NSMutableData* buf = [NSMutableData dataWithLength:16];
    GPBCodedOutputStream* stream = [GPBCodedOutputStream streamWithData:buf];
    GPBUInt32Array* nilArray = nil;
    [stream writeFixed32Array:1 values:nilArray tag:kPackedTag];
    [stream writeFixed32Array:1 values:[GPBUInt32Array array] tag:kPackedTag];
    [stream writeSFixed32Array:1 values:[GPBInt32Array array] tag:kPackedTag];
    [stream writeFloatArray:1 values:[GPBFloatArray array] tag:kPackedTag];
    [stream writeFixed64Array:1 values:[GPBUInt64Array array] tag:kPackedTag];
    [stream writeSFixed64Array:1 values:[GPBInt64Array array] tag:kPackedTag];
    [stream writeDoubleArray:1 values:[GPBDoubleArray array] tag:kPackedTag];
    XCTAssertEqual([stream bytesWritten], (size_t)0);
  }

  // Compare packed bulk output against element-by-element writes across 1-element, multi-element,
  // and buffer-crossing NSOutputStream sizes (covering both buffer-flush and direct-stream paths).
  const NSUInteger counts[] = {1, 5, 64};
  const NSUInteger streamBufferSizes[] = {0, 5, 13};  // 0 = single NSMutableData

  for (size_t ci = 0; ci < sizeof(counts) / sizeof(counts[0]); ++ci) {
    NSUInteger count = counts[ci];
    GPBUInt32Array* u32 = [[GPBUInt32Array alloc] initWithCapacity:count];
    GPBInt32Array* s32 = [[GPBInt32Array alloc] initWithCapacity:count];
    GPBFloatArray* flt = [[GPBFloatArray alloc] initWithCapacity:count];
    GPBUInt64Array* u64 = [[GPBUInt64Array alloc] initWithCapacity:count];
    GPBInt64Array* s64 = [[GPBInt64Array alloc] initWithCapacity:count];
    GPBDoubleArray* dbl = [[GPBDoubleArray alloc] initWithCapacity:count];
    for (NSUInteger i = 0; i < count; ++i) {
      [u32 addValue:(i == 0 ? UINT32_MAX : (uint32_t)(0x01020304U + i))];
      [s32 addValue:(i == 0 ? INT32_MIN : (int32_t)(-(int32_t)i * 1000))];
      [flt addValue:(i == 0 ? -0.0f : (float)i * 1.5f - 10.25f)];
      [u64 addValue:(i == 0 ? UINT64_MAX : (0x0102030405060708ULL + i))];
      [s64 addValue:(i == 0 ? INT64_MIN : (int64_t)(-(int64_t)i * 100000LL))];
      [dbl addValue:(i == 0 ? -0.0 : (double)i * 2.75 - 100.5)];
    }

    // Build expected byte-exact output via per-element write*NoTag: calls.
    NSOutputStream* expOut = [NSOutputStream outputStreamToMemory];
    GPBCodedOutputStream* expStream = [GPBCodedOutputStream streamWithOutputStream:expOut];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 4)];
    [u32 enumerateValuesWithBlock:^(uint32_t v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeFixed32NoTag:v];
    }];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 4)];
    [s32 enumerateValuesWithBlock:^(int32_t v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeSFixed32NoTag:v];
    }];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 4)];
    [flt enumerateValuesWithBlock:^(float v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeFloatNoTag:v];
    }];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 8)];
    [u64 enumerateValuesWithBlock:^(uint64_t v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeFixed64NoTag:v];
    }];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 8)];
    [s64 enumerateValuesWithBlock:^(int64_t v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeSFixed64NoTag:v];
    }];
    [expStream writeRawVarint32:(int32_t)kPackedTag];
    [expStream writeRawVarint32:(int32_t)(count * 8)];
    [dbl enumerateValuesWithBlock:^(double v, __unused NSUInteger idx, __unused BOOL* stop) {
      [expStream writeDoubleNoTag:v];
    }];
    [expStream flush];
    NSData* expected = [expOut propertyForKey:NSStreamDataWrittenToMemoryStreamKey];

    for (size_t bi = 0; bi < sizeof(streamBufferSizes) / sizeof(streamBufferSizes[0]); ++bi) {
      NSUInteger bufSize = streamBufferSizes[bi];
      NSData* actual = nil;
      if (bufSize == 0) {
        NSMutableData* outData = [NSMutableData dataWithLength:expected.length];
        GPBCodedOutputStream* s = [GPBCodedOutputStream streamWithData:outData];
        [s writeFixed32Array:1 values:u32 tag:kPackedTag];
        [s writeSFixed32Array:1 values:s32 tag:kPackedTag];
        [s writeFloatArray:1 values:flt tag:kPackedTag];
        [s writeFixed64Array:1 values:u64 tag:kPackedTag];
        [s writeSFixed64Array:1 values:s64 tag:kPackedTag];
        [s writeDoubleArray:1 values:dbl tag:kPackedTag];
        XCTAssertEqual([s bytesWritten], expected.length);
        actual = outData;
      } else {
        NSOutputStream* outStream = [NSOutputStream outputStreamToMemory];
        GPBCodedOutputStream* s = [[GPBCodedOutputStream alloc]
            initWithOutputStream:outStream
                            data:[NSMutableData dataWithLength:bufSize]];
        [s writeFixed32Array:1 values:u32 tag:kPackedTag];
        [s writeSFixed32Array:1 values:s32 tag:kPackedTag];
        [s writeFloatArray:1 values:flt tag:kPackedTag];
        [s writeFixed64Array:1 values:u64 tag:kPackedTag];
        [s writeSFixed64Array:1 values:s64 tag:kPackedTag];
        [s writeDoubleArray:1 values:dbl tag:kPackedTag];
        [s flush];
        XCTAssertEqual([s bytesWritten], expected.length);
        actual = [outStream propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
        [s release];
      }
      XCTAssertEqualObjects(actual, expected);
    }

    // Undersized NSMutableData must raise OutOfSpace.
    NSMutableData* tiny = [NSMutableData dataWithLength:4];
    GPBCodedOutputStream* tinyStream = [GPBCodedOutputStream streamWithData:tiny];
    XCTAssertThrowsSpecificNamed([tinyStream writeFixed64Array:1 values:u64 tag:kPackedTag],
                                 NSException, GPBCodedOutputStreamException_OutOfSpace);

    [u32 release];
    [s32 release];
    [flt release];
    [u64 release];
    [s64 release];
    [dbl release];
  }
}

@end
