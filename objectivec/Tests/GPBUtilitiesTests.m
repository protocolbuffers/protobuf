// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <XCTest/XCTest.h>
#import <float.h>
#import <locale.h>
#import <math.h>
#import <objc/runtime.h>
#import <stdlib.h>

#import "GPBDescriptor.h"
#import "GPBDescriptor_PackagePrivate.h"
#import "GPBMessage.h"
#import "GPBTestUtilities.h"
#import "GPBUnknownField.h"
#import "GPBUnknownField_PackagePrivate.h"
#import "GPBUtilities.h"
#import "GPBUtilities_PackagePrivate.h"
#import "objectivec/Tests/MapUnittest.pbobjc.h"
#import "objectivec/Tests/Unittest.pbobjc.h"
#import "objectivec/Tests/UnittestObjc.pbobjc.h"

@interface UtilitiesTests : GPBTestCase
@end

@implementation UtilitiesTests

- (void)testRightShiftFunctions {
  XCTAssertEqual((1UL << 31) >> 31, 1UL);
  XCTAssertEqual((int32_t)(1U << 31) >> 31, -1);
  XCTAssertEqual((1ULL << 63) >> 63, 1ULL);
  XCTAssertEqual((int64_t)(1ULL << 63) >> 63, -1LL);

  XCTAssertEqual(GPBLogicalRightShift32((1U << 31), 31), 1);
  XCTAssertEqual(GPBLogicalRightShift64((1ULL << 63), 63), 1LL);
}

- (void)testGPBDecodeTextFormatName {
  uint8_t decodeData[] = {
      // clang-format off
    0x6,
    // An inlined string (first to make sure the leading null is handled
    // correctly, and with a key of zero to check that).
    0x0, 0x0, 'z', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'I', 'J', 0x0,
    // All as is (00 op)
    0x1, 0x0A, 0x0,
    // Underscore, upper + 9 (10 op)
    0x3, 0xCA, 0x0,
    //  Upper + 3 (10 op), underscore, upper + 5 (10 op)
    0x2, 0x44, 0xC6, 0x0,
    // All Upper for 4 (11 op), underscore, underscore, upper + 5 (10 op),
    // underscore, lower + 0 (01 op)
    0x4, 0x64, 0x80, 0xC5, 0xA1, 0x0,
    // 2 byte key: as is + 3 (00 op), underscore, lower + 4 (01 op),
    //   underscore, lower + 3 (01 op), underscore, lower + 1 (01 op),
    //   underscore, lower + 30 (01 op), as is + 30 (00 op), as is + 13 (00 op),
    //   underscore, as is + 3 (00 op)
    0xE8, 0x07, 0x04, 0xA5, 0xA4, 0xA2, 0xBF, 0x1F, 0x0E, 0x84, 0x0,
      // clang-format on
  };
  NSString *inputStr = @"abcdefghIJ";

  // Empty inputs

  XCTAssertNil(GPBDecodeTextFormatName(nil, 1, NULL));
  XCTAssertNil(GPBDecodeTextFormatName(decodeData, 1, NULL));
  XCTAssertNil(GPBDecodeTextFormatName(nil, 1, inputStr));

  // Keys not found.

  XCTAssertNil(GPBDecodeTextFormatName(decodeData, 5, inputStr));
  XCTAssertNil(GPBDecodeTextFormatName(decodeData, -1, inputStr));

  // Some name decodes.

  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 1, inputStr), @"abcdefghIJ");
  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 2, inputStr), @"Abcd_EfghIJ");
  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 3, inputStr), @"_AbcdefghIJ");
  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 4, inputStr), @"ABCD__EfghI_j");

  // An inlined string (and key of zero).
  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 0, inputStr), @"zbcdefghIJ");

  // clang-format off
  // Long name so multiple decode ops are needed.
  inputStr = @"longFieldNameIsLooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooong1000";
  XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 1000, inputStr),
                        @"long_field_name_is_looooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooooong_1000");
  // clang-format on
}

- (void)testGPBDecodeTextFormatNameLocaleIndependentASCII {
  // Verify case conversion uses ASCII rules regardless of LC_CTYPE (e.g. Turkish dotted/dotless
  // I/i where locale-dependent toupper/tolower can differ from ASCII).
  uint8_t decodeData[] = {
      0x3,
      // First upper (10 op, len 3)
      0x1,
      0x43,
      0x0,
      // First lower (01 op, len 3)
      0x2,
      0x23,
      0x0,
      // All upper (11 op, len 3)
      0x3,
      0x63,
      0x0,
  };
  char *savedLocale = setlocale(LC_CTYPE, NULL);
  NSString *savedLocaleCopy = savedLocale ? [NSString stringWithUTF8String:savedLocale] : nil;
  @try {
    // Best-effort switch to Turkish locale if installed on the test host.
    if (setlocale(LC_CTYPE, "tr_TR.UTF-8") == NULL) {
      setlocale(LC_CTYPE, "tr_TR.ISO8859-9");
    }
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 1, @"idA"), @"IdA");
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 2, @"IdA"), @"idA");
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 3, @"idA"), @"IDA");
    // Non-ASCII characters should pass through unchanged rather than being transformed by locale.
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 1, @"\u00e9dA"), @"\u00e9dA");
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 2, @"\u0130dA"), @"\u0130dA");
    XCTAssertEqualObjects(GPBDecodeTextFormatName(decodeData, 3, @"i\u00e9a"), @"I\u00e9A");
  } @finally {
    if (savedLocaleCopy) {
      setlocale(LC_CTYPE, [savedLocaleCopy UTF8String]);
    }
  }
}

- (void)testTextFormatFloatDoubleRoundTrip {
  // Values that lose precision at FLT_DIG (6) / DBL_DIG (15) must fall back to full round-trip
  // precision, while short values stay compact.
  const float kLossyFloat = 1234567.0f;
  const float kNextAfterFloat = nextafterf(1.0f, 2.0f);
  const double kLossyDouble = nextafter(1.0, 2.0);
  const double kPreciseDouble = 1234567890123456.0;

  TestAllTypes *message = [TestAllTypes message];
  message.optionalFloat = kLossyFloat;
  message.optionalDouble = kLossyDouble;
  [message.repeatedFloatArray addValue:0.1f];
  [message.repeatedFloatArray addValue:kNextAfterFloat];
  [message.repeatedDoubleArray addValue:0.2];
  [message.repeatedDoubleArray addValue:kPreciseDouble];

  NSString *text = GPBTextFormatForMessage(message, nil);
  NSArray<NSString *> *lines = [text componentsSeparatedByString:@"\n"];

  // Verify compact values remain compact and lossy values round-trip exactly via strtof/strtod.
  XCTAssertTrue([lines containsObject:@"repeated_float: 0.1"], @"%@", text);
  XCTAssertTrue([lines containsObject:@"repeated_double: 0.2"], @"%@", text);

  BOOL sawOptionalFloat = NO;
  BOOL sawOptionalDouble = NO;
  BOOL sawRepeatedFloat = NO;
  BOOL sawRepeatedDouble = NO;
  for (NSString *line in lines) {
    if ([line hasPrefix:@"optional_float: "]) {
      NSString *valStr = [line substringFromIndex:[@"optional_float: " length]];
      XCTAssertEqual(strtof([valStr UTF8String], NULL), kLossyFloat, @"%@", line);
      sawOptionalFloat = YES;
    } else if ([line hasPrefix:@"optional_double: "]) {
      NSString *valStr = [line substringFromIndex:[@"optional_double: " length]];
      XCTAssertEqual(strtod([valStr UTF8String], NULL), kLossyDouble, @"%@", line);
      sawOptionalDouble = YES;
    } else if ([line hasPrefix:@"repeated_float: "] &&
               ![line isEqualToString:@"repeated_float: 0.1"]) {
      NSString *valStr = [line substringFromIndex:[@"repeated_float: " length]];
      XCTAssertEqual(strtof([valStr UTF8String], NULL), kNextAfterFloat, @"%@", line);
      sawRepeatedFloat = YES;
    } else if ([line hasPrefix:@"repeated_double: "] &&
               ![line isEqualToString:@"repeated_double: 0.2"]) {
      NSString *valStr = [line substringFromIndex:[@"repeated_double: " length]];
      XCTAssertEqual(strtod([valStr UTF8String], NULL), kPreciseDouble, @"%@", line);
      sawRepeatedDouble = YES;
    }
  }
  XCTAssertTrue(sawOptionalFloat);
  XCTAssertTrue(sawOptionalDouble);
  XCTAssertTrue(sawRepeatedFloat);
  XCTAssertTrue(sawRepeatedDouble);

  // Also verify extensions use the same round-trip formatting.
  TestAllExtensions *extMsg = [TestAllExtensions message];
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  [extMsg setExtension:Objc_Protobuf_Tests_extension_OptionalFloatExtension()
                 value:@(kNextAfterFloat)];
  [extMsg setExtension:Objc_Protobuf_Tests_extension_OptionalDoubleExtension()
                 value:@(kLossyDouble)];
#else
  [extMsg setExtension:[UnittestRoot optionalFloatExtension] value:@(kNextAfterFloat)];
  [extMsg setExtension:[UnittestRoot optionalDoubleExtension] value:@(kLossyDouble)];
#endif
  NSString *extText = GPBTextFormatForMessage(extMsg, nil);
  BOOL sawExtFloat = NO;
  BOOL sawExtDouble = NO;
  for (NSString *line in [extText componentsSeparatedByString:@"\n"]) {
    if ([line hasPrefix:@"11: "]) {
      NSString *valStr = [[line substringFromIndex:4] componentsSeparatedByString:@" "][0];
      XCTAssertEqual(strtof([valStr UTF8String], NULL), kNextAfterFloat, @"%@", line);
      sawExtFloat = YES;
    } else if ([line hasPrefix:@"12: "]) {
      NSString *valStr = [[line substringFromIndex:4] componentsSeparatedByString:@" "][0];
      XCTAssertEqual(strtod([valStr UTF8String], NULL), kLossyDouble, @"%@", line);
      sawExtDouble = YES;
    }
  }
  XCTAssertTrue(sawExtFloat, @"%@", extText);
  XCTAssertTrue(sawExtDouble, @"%@", extText);

  // Verify float/double formatting remains '.'-delimited under a comma-decimal LC_NUMERIC locale.
  char *savedNumericLocale = setlocale(LC_NUMERIC, NULL);
  NSString *savedNumericCopy =
      savedNumericLocale ? [NSString stringWithUTF8String:savedNumericLocale] : nil;
  @try {
    if (setlocale(LC_NUMERIC, "de_DE.UTF-8") == NULL) {
      setlocale(LC_NUMERIC, "fr_FR.UTF-8");
    }
    TestAllTypes *localeMsg = [TestAllTypes message];
    localeMsg.optionalFloat = 0.1f;
    localeMsg.optionalDouble = kLossyDouble;
    NSString *localeText = GPBTextFormatForMessage(localeMsg, nil);
    XCTAssertTrue([localeText containsString:@"optional_float: 0.1\n"], @"%@", localeText);
    XCTAssertFalse([localeText containsString:@","], @"%@", localeText);
  } @finally {
    if (savedNumericCopy) {
      setlocale(LC_NUMERIC, [savedNumericCopy UTF8String]);
    }
  }

  // Non-finite float/double values should format without crashing or looping.
  TestAllTypes *nonFinite = [TestAllTypes message];
  nonFinite.optionalFloat = INFINITY;
  nonFinite.optionalDouble = -INFINITY;
  [nonFinite.repeatedFloatArray addValue:NAN];
  NSString *nonFiniteText = GPBTextFormatForMessage(nonFinite, nil);
  XCTAssertTrue([nonFiniteText containsString:@"optional_float: inf\n"], @"%@", nonFiniteText);
  XCTAssertTrue([nonFiniteText containsString:@"optional_double: -inf\n"], @"%@", nonFiniteText);
  XCTAssertTrue([nonFiniteText containsString:@"repeated_float: nan\n"], @"%@", nonFiniteText);
}

- (void)testTextFormatBytesHighBitValues {
  // Exercise signed-char and locale-printable boundary values (0x00, 0x1F, 0x20, 0x7E, 0x7F, 0x80,
  // 0xA0, 0xE9, 0xFE, 0xFF), including under a single-byte 8-bit LC_CTYPE locale.
  const uint8_t rawBytes[] = {0x00, 0x1F, ' ', '~', 0x7F, 0x80, 0xA0, 0xE9, 0xFE, 0xFF};
  TestAllTypes *message = [TestAllTypes message];
  message.optionalBytes = [NSData dataWithBytes:rawBytes length:sizeof(rawBytes)];
  NSString *expected = @"optional_bytes: \"\\000\\037 ~\\177\\200\\240\\351\\376\\377\"\n";
  XCTAssertEqualObjects(GPBTextFormatForMessage(message, nil), expected);

  char *savedLocale = setlocale(LC_CTYPE, NULL);
  NSString *savedLocaleCopy = savedLocale ? [NSString stringWithUTF8String:savedLocale] : nil;
  @try {
    if (setlocale(LC_CTYPE, "en_US.ISO8859-1") == NULL) {
      setlocale(LC_CTYPE, "tr_TR.ISO8859-9");
    }
    XCTAssertEqualObjects(GPBTextFormatForMessage(message, nil), expected);
  } @finally {
    if (savedLocaleCopy) {
      setlocale(LC_CTYPE, [savedLocaleCopy UTF8String]);
    }
  }
}

- (void)testTextFormat {
  TestAllTypes *message = [TestAllTypes message];

  // Not kGPBDefaultRepeatCount because we are comparing to golden master file
  // which was generated with 2.
  [self setAllFields:message repeatedCount:2];

  NSString *result = GPBTextFormatForMessage(message, nil);

  NSString *fileName = @"text_format_unittest_data.txt";
  NSData *resultData = [result dataUsingEncoding:NSUTF8StringEncoding];
  NSData *expectedData = [self getDataFileNamed:fileName dataToWrite:resultData];
  NSString *expected = [[NSString alloc] initWithData:expectedData encoding:NSUTF8StringEncoding];
  XCTAssertEqualObjects(expected, result);
  [expected release];
}

- (void)testTextFormatExtra {
  // -testTextFormat uses all protos with fields that don't require special
  // handing for figuring out the names.  The ObjC proto has a bunch of oddball
  // field and enum names that require the decode info to get right, so this
  // confirms they generated and decoded correctly.

  self_Class *message = [self_Class message];
  message.cmd = YES;
  message.isProxy_p = YES;
  message.subEnum = self_autorelease_RetainCount;
  message.new_p.copy_p = @"foo";

  // clang-format off
  NSString *expected = @"_cmd: true\n"
                       @"isProxy: true\n"
                       @"SubEnum: retainCount\n"
                       @"New {\n"
                       @"  copy: \"foo\"\n"
                       @"}\n";
  // clang-format on
  NSString *result = GPBTextFormatForMessage(message, nil);
  XCTAssertEqualObjects(expected, result);
}

- (void)testTextFormatMaps {
  TestMap *message = [TestMap message];

  // Map iteration order doesn't have to be stable, so use only one entry.
  [self setAllMapFields:message numEntries:1];

  NSString *result = GPBTextFormatForMessage(message, nil);

  NSString *fileName = @"text_format_map_unittest_data.txt";
  NSData *resultData = [result dataUsingEncoding:NSUTF8StringEncoding];
  NSData *expectedData = [self getDataFileNamed:fileName dataToWrite:resultData];
  NSString *expected = [[NSString alloc] initWithData:expectedData encoding:NSUTF8StringEncoding];
  XCTAssertEqualObjects(expected, result);
  [expected release];
}

- (void)testTextFormatExtensions {
  TestAllExtensions *message = [TestAllExtensions message];

  // Not kGPBDefaultRepeatCount because we are comparing to golden master file
  // which was generated with 2.
  [self setAllExtensions:message repeatedCount:2];

  NSString *result = GPBTextFormatForMessage(message, nil);

  // NOTE: ObjC TextFormat doesn't have the proper extension names so it
  // uses comments for the ObjC name and raw numbers for the fields instead
  // of the bracketed extension name.
  NSString *fileName = @"text_format_extensions_unittest_data.txt";
  NSData *resultData = [result dataUsingEncoding:NSUTF8StringEncoding];
  NSData *expectedData = [self getDataFileNamed:fileName dataToWrite:resultData];
  NSString *expected = [[NSString alloc] initWithData:expectedData encoding:NSUTF8StringEncoding];
  XCTAssertEqualObjects(expected, result);
  [expected release];
}

- (void)testTextFormatUnknownFields {
  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] init] autorelease];
  [ufs addFieldNumber:100 varint:5];
  [ufs addFieldNumber:100 varint:4];
  [ufs addFieldNumber:10 varint:1];
  [ufs addFieldNumber:300 fixed32:0x50];
  [ufs addFieldNumber:300 fixed32:0x40];
  [ufs addFieldNumber:10 fixed32:0x10];
  [ufs addFieldNumber:200 fixed64:0x5000];
  [ufs addFieldNumber:200 fixed64:0x4000];
  [ufs addFieldNumber:10 fixed64:0x1000];
  [ufs addFieldNumber:10 lengthDelimited:DataFromCStr("foo")];
  [ufs addFieldNumber:10 lengthDelimited:DataFromCStr("bar")];
  GPBUnknownFields *group = [ufs addGroupWithFieldNumber:150];
  [group addFieldNumber:2 varint:2];
  [group addFieldNumber:1 varint:1];
  group = [ufs addGroupWithFieldNumber:150];
  [group addFieldNumber:1 varint:1];
  [group addFieldNumber:3 fixed32:0x3];
  [group addFieldNumber:2 fixed64:0x2];
  TestEmptyMessage *message = [TestEmptyMessage message];
  XCTAssertTrue([message mergeUnknownFields:ufs extensionRegistry:nil error:NULL]);

  NSString *expected = @"# --- Unknown fields ---\n"
                       @"10: 1\n"
                       @"10: 0x10\n"
                       @"10: 0x1000\n"
                       @"10: \"foo\"\n"
                       @"10: \"bar\"\n"
                       @"100: 5\n"
                       @"100: 4\n"
                       @"150: {\n"
                       @"  1: 1\n"
                       @"  2: 2\n"
                       @"}\n"
                       @"150: {\n"
                       @"  1: 1\n"
                       @"  2: 0x2\n"
                       @"  3: 0x3\n"
                       @"}\n"
                       @"200: 0x5000\n"
                       @"200: 0x4000\n"
                       @"300: 0x50\n"
                       @"300: 0x40\n";
  NSString *result = GPBTextFormatForMessage(message, nil);
  XCTAssertEqualObjects(expected, result);
}

- (void)testTextFormatUnknownFieldsCrash {
  GPBUnknownFields *ufs = [[[GPBUnknownFields alloc] init] autorelease];
  GPBUnknownFields *current = ufs;

  // Nest single groups deep enough to force a heap-allocated indent string.
  for (int i = 0; i < 15; ++i) {
    current = [current addGroupWithFieldNumber:150];
  }

  // Now add multiple siblings at that deep level to trigger reuse/release.
  for (int i = 0; i < 10; ++i) {
    GPBUnknownFields *sibling = [current addGroupWithFieldNumber:151];
    [sibling addFieldNumber:1 varint:1];
  }

  TestEmptyMessage *message = [TestEmptyMessage message];
  XCTAssertTrue([message mergeUnknownFields:ufs extensionRegistry:nil error:NULL]);

  @autoreleasepool {
    [message description];
  }
}

- (void)testSetRepeatedFields {
  TestAllTypes *message = [TestAllTypes message];

  NSDictionary *repeatedFieldValues = @{
    @"repeatedStringArray" : [@[ @"foo", @"bar" ] mutableCopy],
    @"repeatedBoolArray" : [GPBBoolArray arrayWithValue:YES],
    @"repeatedInt32Array" : [GPBInt32Array arrayWithValue:14],
    @"repeatedInt64Array" : [GPBInt64Array arrayWithValue:15],
    @"repeatedUint32Array" : [GPBUInt32Array arrayWithValue:16],
    @"repeatedUint64Array" : [GPBUInt64Array arrayWithValue:16],
    @"repeatedFloatArray" : [GPBFloatArray arrayWithValue:16],
    @"repeatedDoubleArray" : [GPBDoubleArray arrayWithValue:16],
    @"repeatedNestedEnumArray" :
        [GPBEnumArray arrayWithValidationFunction:TestAllTypes_NestedEnum_IsValidValue
                                         rawValue:TestAllTypes_NestedEnum_Foo],
  };
  for (NSString *fieldName in repeatedFieldValues) {
    GPBFieldDescriptor *field = [message.descriptor fieldWithName:fieldName];
    XCTAssertNotNil(field, @"No field with name: %@", fieldName);
    id expectedValues = repeatedFieldValues[fieldName];
    GPBSetMessageRepeatedField(message, field, expectedValues);
    XCTAssertEqualObjects(expectedValues, [message valueForKeyPath:fieldName]);
  }
}

- (void)testClearMessageField_SingularFields {
  TestAllTypes *message = [TestAllTypes message];
  GPBDescriptor *desc = [TestAllTypes descriptor];
  GPBFieldDescriptor *intField = [desc fieldWithNumber:TestAllTypes_FieldNumber_OptionalInt32];
  GPBFieldDescriptor *strField = [desc fieldWithNumber:TestAllTypes_FieldNumber_OptionalString];
  GPBFieldDescriptor *msgField =
      [desc fieldWithNumber:TestAllTypes_FieldNumber_OptionalNestedMessage];

  // Clearing unset fields is a no-op.
  GPBClearMessageField(message, intField);
  GPBClearMessageField(message, strField);
  GPBClearMessageField(message, msgField);
  XCTAssertFalse(message.hasOptionalInt32);
  XCTAssertFalse(message.hasOptionalString);
  XCTAssertFalse(message.hasOptionalNestedMessage);

  message.optionalInt32 = 42;
  message.optionalString = @"hello";
  message.optionalNestedMessage.bb = 7;

  GPBClearMessageField(message, intField);
  GPBClearMessageField(message, strField);
  GPBClearMessageField(message, msgField);
  XCTAssertFalse(message.hasOptionalInt32);
  XCTAssertEqual(message.optionalInt32, 0);
  XCTAssertFalse(message.hasOptionalString);
  XCTAssertEqualObjects(message.optionalString, @"");
  XCTAssertFalse(message.hasOptionalNestedMessage);
}

- (void)testClearMessageField_RepeatedFields {
  TestAllTypes *message = [TestAllTypes message];
  GPBDescriptor *desc = [TestAllTypes descriptor];
  GPBFieldDescriptor *strArrayField =
      [desc fieldWithNumber:TestAllTypes_FieldNumber_RepeatedStringArray];
  GPBFieldDescriptor *intArrayField =
      [desc fieldWithNumber:TestAllTypes_FieldNumber_RepeatedInt32Array];
  GPBFieldDescriptor *enumArrayField =
      [desc fieldWithNumber:TestAllTypes_FieldNumber_RepeatedNestedEnumArray];

  // Unset repeated fields.
  GPBClearMessageField(message, strArrayField);
  GPBClearMessageField(message, intArrayField);
  GPBClearMessageField(message, enumArrayField);
  XCTAssertFalse(GPBMessageHasFieldSet(message, strArrayField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, intArrayField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, enumArrayField));

  // Empty autocreated repeated arrays: clearing severs the autocreator cleanly.
  NSMutableArray *oldStrArray = [message.repeatedStringArray retain];
  GPBInt32Array *oldIntArray = [message.repeatedInt32Array retain];
  GPBEnumArray *oldEnumArray = [message.repeatedNestedEnumArray retain];
  GPBClearMessageField(message, strArrayField);
  GPBClearMessageField(message, intArrayField);
  GPBClearMessageField(message, enumArrayField);
  [oldStrArray addObject:@"detached"];
  [oldIntArray addValue:99];
  [oldEnumArray addValue:TestAllTypes_NestedEnum_Foo];
  XCTAssertEqual(message.repeatedStringArray_Count, 0U);
  XCTAssertEqual(message.repeatedInt32Array_Count, 0U);
  XCTAssertEqual(message.repeatedNestedEnumArray_Count, 0U);
  [oldStrArray release];
  [oldIntArray release];
  [oldEnumArray release];

  // Populated repeated fields.
  [message.repeatedStringArray addObject:@"a"];
  [message.repeatedInt32Array addValue:1];
  [message.repeatedNestedEnumArray addValue:TestAllTypes_NestedEnum_Bar];
  XCTAssertTrue(GPBMessageHasFieldSet(message, strArrayField));
  XCTAssertTrue(GPBMessageHasFieldSet(message, intArrayField));
  XCTAssertTrue(GPBMessageHasFieldSet(message, enumArrayField));

  GPBClearMessageField(message, strArrayField);
  GPBClearMessageField(message, intArrayField);
  GPBClearMessageField(message, enumArrayField);
  XCTAssertFalse(GPBMessageHasFieldSet(message, strArrayField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, intArrayField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, enumArrayField));
  XCTAssertEqual(message.repeatedStringArray_Count, 0U);
  XCTAssertEqual(message.repeatedInt32Array_Count, 0U);
  XCTAssertEqual(message.repeatedNestedEnumArray_Count, 0U);
}

- (void)testClearMessageField_MapFields {
  TestMap *message = [TestMap message];
  GPBDescriptor *desc = [TestMap descriptor];
  GPBFieldDescriptor *strStrField = [desc fieldWithNumber:TestMap_FieldNumber_MapStringString];
  GPBFieldDescriptor *intIntField = [desc fieldWithNumber:TestMap_FieldNumber_MapInt32Int32];
  GPBFieldDescriptor *boolBoolField = [desc fieldWithNumber:TestMap_FieldNumber_MapBoolBool];
  GPBFieldDescriptor *intEnumField = [desc fieldWithNumber:TestMap_FieldNumber_MapInt32Enum];

  // Unset maps.
  GPBClearMessageField(message, strStrField);
  GPBClearMessageField(message, intIntField);
  GPBClearMessageField(message, boolBoolField);
  GPBClearMessageField(message, intEnumField);

  // Empty autocreated maps: clearing severs the autocreator cleanly.
  NSMutableDictionary *oldStrMap = [message.mapStringString retain];
  GPBInt32Int32Dictionary *oldIntMap = [message.mapInt32Int32 retain];
  GPBBoolBoolDictionary *oldBoolMap = [message.mapBoolBool retain];
  GPBInt32EnumDictionary *oldEnumMap = [message.mapInt32Enum retain];
  GPBClearMessageField(message, strStrField);
  GPBClearMessageField(message, intIntField);
  GPBClearMessageField(message, boolBoolField);
  GPBClearMessageField(message, intEnumField);
  oldStrMap[@"k"] = @"detached";
  [oldIntMap setInt32:1 forKey:1];
  [oldBoolMap setBool:YES forKey:YES];
  [oldEnumMap setEnum:MapEnum_MapEnumBar forKey:1];
  XCTAssertEqual(message.mapStringString_Count, 0U);
  XCTAssertEqual(message.mapInt32Int32_Count, 0U);
  XCTAssertEqual(message.mapBoolBool_Count, 0U);
  XCTAssertEqual(message.mapInt32Enum_Count, 0U);
  [oldStrMap release];
  [oldIntMap release];
  [oldBoolMap release];
  [oldEnumMap release];

  // Populated maps.
  message.mapStringString[@"k"] = @"v";
  [message.mapInt32Int32 setInt32:10 forKey:20];
  [message.mapBoolBool setBool:YES forKey:NO];
  [message.mapInt32Enum setEnum:MapEnum_MapEnumBaz forKey:30];
  XCTAssertTrue(GPBMessageHasFieldSet(message, strStrField));
  XCTAssertTrue(GPBMessageHasFieldSet(message, intIntField));
  XCTAssertTrue(GPBMessageHasFieldSet(message, boolBoolField));
  XCTAssertTrue(GPBMessageHasFieldSet(message, intEnumField));

  GPBClearMessageField(message, strStrField);
  GPBClearMessageField(message, intIntField);
  GPBClearMessageField(message, boolBoolField);
  GPBClearMessageField(message, intEnumField);
  XCTAssertFalse(GPBMessageHasFieldSet(message, strStrField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, intIntField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, boolBoolField));
  XCTAssertFalse(GPBMessageHasFieldSet(message, intEnumField));
  XCTAssertEqual(message.mapStringString_Count, 0U);
  XCTAssertEqual(message.mapInt32Int32_Count, 0U);
  XCTAssertEqual(message.mapBoolBool_Count, 0U);
  XCTAssertEqual(message.mapInt32Enum_Count, 0U);
}

- (void)testClearMessageField_OneofField {
  TestOneof2 *message = [TestOneof2 message];
  GPBDescriptor *desc = [TestOneof2 descriptor];
  GPBFieldDescriptor *fooStringField = [desc fieldWithNumber:TestOneof2_FieldNumber_FooString];
  message.fooString = @"oneof";
  XCTAssertEqual(message.fooOneOfCase, TestOneof2_Foo_OneOfCase_FooString);
  GPBClearMessageField(message, fooStringField);
  XCTAssertEqual(message.fooOneOfCase, TestOneof2_Foo_OneOfCase_GPBUnsetOneOfCase);
  XCTAssertEqualObjects(message.fooString, @"");
}

- (void)testClearMessageField_AutocreatedSubmessageVisibility {
  // Clearing an unset repeated field on an autocreated submessage must not make the submessage
  // visible to its parent.
  NestedTestAllTypes *outer = [NestedTestAllTypes message];
  GPBFieldDescriptor *repeatedIntField =
      [[TestAllTypes descriptor] fieldWithNumber:TestAllTypes_FieldNumber_RepeatedInt32Array];
  XCTAssertNotNil(outer.payload.repeatedInt32Array);
  XCTAssertFalse(outer.hasPayload);
  GPBClearMessageField(outer.payload, repeatedIntField);
  XCTAssertFalse(outer.hasPayload);
}

// Helper to add an unknown field data to messages.
static void AddUnknownFields(GPBMessage *message, int num) {
  GPBUnknownFields *ufs = [[GPBUnknownFields alloc] init];
  [ufs addFieldNumber:num varint:num];
  // Can't fail since it is a varint.
  [message mergeUnknownFields:ufs extensionRegistry:nil error:NULL];
  [ufs release];
}

static BOOL HasUnknownFields(GPBMessage *message) {
  GPBUnknownFields *ufs = [[GPBUnknownFields alloc] initFromMessage:message];
  BOOL result = !ufs.empty;
  [ufs release];
  return result;
}

- (void)testDropMessageUnknownFieldsRecursively {
  TestAllExtensions *message = [TestAllExtensions message];

  // Give it unknownFields.
  AddUnknownFields(message, 1777);

  // Given it extensions that include a message with unknown fields of its own.
  {
    // Int
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message setExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension() value:@5];
#else
    [message setExtension:[UnittestRoot optionalInt32Extension] value:@5];
#endif

    // Group
    OptionalGroup_extension *optionalGroup = [OptionalGroup_extension message];
    optionalGroup.a = 123;
    AddUnknownFields(optionalGroup, 1779);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message setExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()
                    value:optionalGroup];
#else
    [message setExtension:[UnittestRoot optionalGroupExtension] value:optionalGroup];
#endif

    // Message
    TestAllTypes_NestedMessage *nestedMessage = [TestAllTypes_NestedMessage message];
    nestedMessage.bb = 456;
    AddUnknownFields(nestedMessage, 1778);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message setExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()
                    value:nestedMessage];
#else
    [message setExtension:[UnittestRoot optionalNestedMessageExtension] value:nestedMessage];
#endif

    // Repeated Group
    RepeatedGroup_extension *repeatedGroup = [[RepeatedGroup_extension alloc] init];
    repeatedGroup.a = 567;
    AddUnknownFields(repeatedGroup, 1780);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message addExtension:Objc_Protobuf_Tests_extension_RepeatedGroupExtension()
                    value:repeatedGroup];
#else
    [message addExtension:[UnittestRoot repeatedGroupExtension] value:repeatedGroup];
#endif
    [repeatedGroup release];

    // Repeated Message
    nestedMessage = [[TestAllTypes_NestedMessage alloc] init];
    nestedMessage.bb = 678;
    AddUnknownFields(nestedMessage, 1781);
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    [message addExtension:Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension()
                    value:nestedMessage];
#else
    [message addExtension:[UnittestRoot repeatedNestedMessageExtension] value:nestedMessage];
#endif
    [nestedMessage release];
  }

  // Confirm everything is there.

  XCTAssertNotNil(message);
  XCTAssertTrue(HasUnknownFields(message));
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()]);
#else
  XCTAssertTrue([message hasExtension:[UnittestRoot optionalInt32Extension]]);
#endif

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
    OptionalGroup_extension *optionalGroup =
        [message getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot optionalGroupExtension]]);
    OptionalGroup_extension *optionalGroup =
        [message getExtension:[UnittestRoot optionalGroupExtension]];
#endif
    XCTAssertNotNil(optionalGroup);
    XCTAssertEqual(optionalGroup.a, 123);
    XCTAssertTrue(HasUnknownFields(optionalGroup));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue(
        [message hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()]);
    TestAllTypes_NestedMessage *nestedMessage =
        [message getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot optionalNestedMessageExtension]]);
    TestAllTypes_NestedMessage *nestedMessage =
        [message getExtension:[UnittestRoot optionalNestedMessageExtension]];
#endif
    XCTAssertNotNil(nestedMessage);
    XCTAssertEqual(nestedMessage.bb, 456);
    XCTAssertTrue(HasUnknownFields(nestedMessage));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_RepeatedGroupExtension()]);
    NSArray *repeatedGroups =
        [message getExtension:Objc_Protobuf_Tests_extension_RepeatedGroupExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot repeatedGroupExtension]]);
    NSArray *repeatedGroups = [message getExtension:[UnittestRoot repeatedGroupExtension]];
#endif
    XCTAssertEqual(repeatedGroups.count, (NSUInteger)1);
    RepeatedGroup_extension *repeatedGroup = repeatedGroups.firstObject;
    XCTAssertNotNil(repeatedGroup);
    XCTAssertEqual(repeatedGroup.a, 567);
    XCTAssertTrue(HasUnknownFields(repeatedGroup));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue(
        [message hasExtension:Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension()]);
    NSArray *repeatedNestedMessages =
        [message getExtension:Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot repeatedNestedMessageExtension]]);
    NSArray *repeatedNestedMessages =
        [message getExtension:[UnittestRoot repeatedNestedMessageExtension]];
#endif
    XCTAssertEqual(repeatedNestedMessages.count, (NSUInteger)1);
    TestAllTypes_NestedMessage *repeatedNestedMessage = repeatedNestedMessages.firstObject;
    XCTAssertNotNil(repeatedNestedMessage);
    XCTAssertEqual(repeatedNestedMessage.bb, 678);
    XCTAssertTrue(HasUnknownFields(repeatedNestedMessage));
  }

  // Drop them.
  GPBMessageDropUnknownFieldsRecursively(message);

  // Confirm unknowns are gone from within the messages.

  XCTAssertNotNil(message);
  XCTAssertFalse(HasUnknownFields(message));
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
  XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_OptionalInt32Extension()]);
#else
  XCTAssertTrue([message hasExtension:[UnittestRoot optionalInt32Extension]]);
#endif

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()]);
    OptionalGroup_extension *optionalGroup =
        [message getExtension:Objc_Protobuf_Tests_extension_OptionalGroupExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot optionalGroupExtension]]);
    OptionalGroup_extension *optionalGroup =
        [message getExtension:[UnittestRoot optionalGroupExtension]];
#endif
    XCTAssertNotNil(optionalGroup);
    XCTAssertEqual(optionalGroup.a, 123);
    XCTAssertFalse(HasUnknownFields(optionalGroup));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue(
        [message hasExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()]);
    TestAllTypes_NestedMessage *nestedMessage =
        [message getExtension:Objc_Protobuf_Tests_extension_OptionalNestedMessageExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot optionalNestedMessageExtension]]);
    TestAllTypes_NestedMessage *nestedMessage =
        [message getExtension:[UnittestRoot optionalNestedMessageExtension]];
#endif
    XCTAssertNotNil(nestedMessage);
    XCTAssertEqual(nestedMessage.bb, 456);
    XCTAssertFalse(HasUnknownFields(nestedMessage));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue([message hasExtension:Objc_Protobuf_Tests_extension_RepeatedGroupExtension()]);
    NSArray *repeatedGroups =
        [message getExtension:Objc_Protobuf_Tests_extension_RepeatedGroupExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot repeatedGroupExtension]]);
    NSArray *repeatedGroups = [message getExtension:[UnittestRoot repeatedGroupExtension]];
#endif
    XCTAssertEqual(repeatedGroups.count, (NSUInteger)1);
    RepeatedGroup_extension *repeatedGroup = repeatedGroups.firstObject;
    XCTAssertNotNil(repeatedGroup);
    XCTAssertEqual(repeatedGroup.a, 567);
    XCTAssertFalse(HasUnknownFields(repeatedGroup));
  }

  {
#if defined(GPB_UNITTEST_USE_C_FUNCTION_FOR_EXTENSIONS)
    XCTAssertTrue(
        [message hasExtension:Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension()]);
    NSArray *repeatedNestedMessages =
        [message getExtension:Objc_Protobuf_Tests_extension_RepeatedNestedMessageExtension()];
#else
    XCTAssertTrue([message hasExtension:[UnittestRoot repeatedNestedMessageExtension]]);
    NSArray *repeatedNestedMessages =
        [message getExtension:[UnittestRoot repeatedNestedMessageExtension]];
#endif
    XCTAssertEqual(repeatedNestedMessages.count, (NSUInteger)1);
    TestAllTypes_NestedMessage *repeatedNestedMessage = repeatedNestedMessages.firstObject;
    XCTAssertNotNil(repeatedNestedMessage);
    XCTAssertEqual(repeatedNestedMessage.bb, 678);
    XCTAssertFalse(HasUnknownFields(repeatedNestedMessage));
  }
}

- (void)testDropMessageUnknownFieldsRecursively_Maps {
  TestMap *message = [TestMap message];

  {
    ForeignMessage *foreignMessage = [ForeignMessage message];
    AddUnknownFields(foreignMessage, 1000);
    [message.mapInt32ForeignMessage setObject:foreignMessage forKey:100];

    foreignMessage = [ForeignMessage message];
    AddUnknownFields(foreignMessage, 1001);
    [message.mapStringForeignMessage setObject:foreignMessage forKey:@"101"];
  }

  // Confirm everything is there.

  XCTAssertNotNil(message);

  {
    ForeignMessage *foreignMessage = [message.mapInt32ForeignMessage objectForKey:100];
    XCTAssertNotNil(foreignMessage);
    XCTAssertTrue(HasUnknownFields(foreignMessage));
  }

  {
    ForeignMessage *foreignMessage = [message.mapStringForeignMessage objectForKey:@"101"];
    XCTAssertNotNil(foreignMessage);
    XCTAssertTrue(HasUnknownFields(foreignMessage));
  }

  GPBMessageDropUnknownFieldsRecursively(message);

  // Confirm unknowns are gone from within the messages.

  XCTAssertNotNil(message);

  {
    ForeignMessage *foreignMessage = [message.mapInt32ForeignMessage objectForKey:100];
    XCTAssertNotNil(foreignMessage);
    XCTAssertFalse(HasUnknownFields(foreignMessage));
  }

  {
    ForeignMessage *foreignMessage = [message.mapStringForeignMessage objectForKey:@"101"];
    XCTAssertNotNil(foreignMessage);
    XCTAssertFalse(HasUnknownFields(foreignMessage));
  }
}

@end
