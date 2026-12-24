// Protocol Buffers - Google's data interchange format
// Copyright 2017 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import <Foundation/Foundation.h>
#import <XCTest/XCTest.h>
#import <locale.h>
#import <math.h>
#import <stdlib.h>
#import <xlocale.h>

#import "GPBCodedOutputStream.h"
#import "GPBDictionary.h"
#import "GPBDictionary_PackagePrivate.h"
#import "GPBTestUtilities.h"
#import "GPBUtilities.h"
#import "objectivec/Tests/UnittestMapAllTypes.pbobjc.h"
#import "objectivec/Tests/UnittestRuntimeProto2.pbobjc.h"

#pragma mark - GPBAutocreatedDictionary Tests

// These are hand written tests to double check some behaviors of the
// GPBAutocreatedDictionary.  The GPBDictionary+[type]Tests files are generate
// tests.

// NOTE: GPBAutocreatedDictionary is private to the library, users of the
// library should never have to directly deal with this class.

@interface GPBAutocreatedDictionaryTests : XCTestCase
@end

@implementation GPBAutocreatedDictionaryTests

- (void)testEquality {
  GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];

  XCTAssertTrue([dict isEqual:@{}]);
  XCTAssertTrue([dict isEqualToDictionary:@{}]);

  XCTAssertFalse([dict isEqual:@{@"foo" : @"bar"}]);
  XCTAssertFalse([dict isEqualToDictionary:@{@"foo" : @"bar"}]);

  [dict setObject:@"bar" forKey:@"foo"];

  XCTAssertFalse([dict isEqual:@{}]);
  XCTAssertFalse([dict isEqualToDictionary:@{}]);
  XCTAssertTrue([dict isEqual:@{@"foo" : @"bar"}]);
  XCTAssertTrue([dict isEqualToDictionary:@{@"foo" : @"bar"}]);
  XCTAssertFalse([dict isEqual:@{@"bar" : @"baz"}]);
  XCTAssertFalse([dict isEqualToDictionary:@{@"bar" : @"baz"}]);

  GPBAutocreatedDictionary *dict2 = [[GPBAutocreatedDictionary alloc] init];

  XCTAssertFalse([dict isEqual:dict2]);
  XCTAssertFalse([dict isEqualToDictionary:dict2]);

  [dict2 setObject:@"mumble" forKey:@"foo"];
  XCTAssertFalse([dict isEqual:dict2]);
  XCTAssertFalse([dict isEqualToDictionary:dict2]);

  [dict2 setObject:@"bar" forKey:@"foo"];
  XCTAssertTrue([dict isEqual:dict2]);
  XCTAssertTrue([dict isEqualToDictionary:dict2]);

  [dict2 release];
  [dict release];
}

- (void)testCopy {
  {
    GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];

    NSDictionary *cpy = [dict copy];
    XCTAssertTrue(cpy != dict);  // Ptr compare
    XCTAssertTrue([cpy isKindOfClass:[NSDictionary class]]);
    XCTAssertFalse([cpy isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy.count, (NSUInteger)0);

    NSDictionary *cpy2 = [dict copy];
    XCTAssertTrue(cpy2 != dict);  // Ptr compare
    // Can't compare cpy and cpy2 because NSDictionary has a singleton empty
    // dictionary it uses, so the ptrs are the same.
    XCTAssertTrue([cpy2 isKindOfClass:[NSDictionary class]]);
    XCTAssertFalse([cpy2 isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy2 isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy2.count, (NSUInteger)0);

    [cpy2 release];
    [cpy release];
    [dict release];
  }

  {
    GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];

    NSMutableDictionary *cpy = [dict mutableCopy];
    XCTAssertTrue(cpy != dict);  // Ptr compare
    XCTAssertTrue([cpy isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy.count, (NSUInteger)0);

    NSMutableDictionary *cpy2 = [dict mutableCopy];
    XCTAssertTrue(cpy2 != dict);  // Ptr compare
    XCTAssertTrue(cpy2 != cpy);   // Ptr compare
    XCTAssertTrue([cpy2 isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy2 isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy2.count, (NSUInteger)0);

    [cpy2 release];
    [cpy release];
    [dict release];
  }

  {
    GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];
    dict[@"foo"] = @"bar";
    dict[@"baz"] = @"mumble";

    NSDictionary *cpy = [dict copy];
    XCTAssertTrue(cpy != dict);  // Ptr compare
    XCTAssertTrue([cpy isKindOfClass:[NSDictionary class]]);
    XCTAssertFalse([cpy isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy.count, (NSUInteger)2);
    XCTAssertEqualObjects(cpy[@"foo"], @"bar");
    XCTAssertEqualObjects(cpy[@"baz"], @"mumble");

    NSDictionary *cpy2 = [dict copy];
    XCTAssertTrue(cpy2 != dict);  // Ptr compare
    XCTAssertTrue(cpy2 != cpy);   // Ptr compare
    XCTAssertTrue([cpy2 isKindOfClass:[NSDictionary class]]);
    XCTAssertFalse([cpy2 isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy2.count, (NSUInteger)2);
    XCTAssertEqualObjects(cpy2[@"foo"], @"bar");
    XCTAssertEqualObjects(cpy2[@"baz"], @"mumble");

    [cpy2 release];
    [cpy release];
    [dict release];
  }

  {
    GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];
    dict[@"foo"] = @"bar";
    dict[@"baz"] = @"mumble";

    NSMutableDictionary *cpy = [dict mutableCopy];
    XCTAssertTrue(cpy != dict);  // Ptr compare
    XCTAssertTrue([cpy isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy.count, (NSUInteger)2);
    XCTAssertEqualObjects(cpy[@"foo"], @"bar");
    XCTAssertEqualObjects(cpy[@"baz"], @"mumble");

    NSMutableDictionary *cpy2 = [dict mutableCopy];
    XCTAssertTrue(cpy2 != dict);  // Ptr compare
    XCTAssertTrue(cpy2 != cpy);   // Ptr compare
    XCTAssertTrue([cpy2 isKindOfClass:[NSMutableDictionary class]]);
    XCTAssertFalse([cpy2 isKindOfClass:[GPBAutocreatedDictionary class]]);
    XCTAssertEqual(cpy2.count, (NSUInteger)2);
    XCTAssertEqualObjects(cpy2[@"foo"], @"bar");
    XCTAssertEqualObjects(cpy2[@"baz"], @"mumble");

    [cpy2 release];
    [cpy release];
    [dict release];
  }
}

- (void)testKeyEnumeratorOnEmptyDictionary {
  GPBAutocreatedDictionary *dict = [[GPBAutocreatedDictionary alloc] init];

  NSEnumerator *keys = [dict keyEnumerator];
  XCTAssertNotNil(keys);
  XCTAssertNil([keys nextObject]);

  NSEnumerator *objects = [dict objectEnumerator];
  XCTAssertNotNil(objects);
  XCTAssertNil([objects nextObject]);

  XCTAssertEqualObjects([dict allKeys], @[]);
  XCTAssertEqualObjects([dict allValues], @[]);
  for (__unused id key in dict) {
    XCTFail(@"Empty dictionary should not yield any keys");
  }

  dict[@"foo"] = @"bar";
  XCTAssertEqualObjects([[dict keyEnumerator] allObjects], @[ @"foo" ]);
  XCTAssertEqualObjects([[dict objectEnumerator] allObjects], @[ @"bar" ]);

  [dict release];
}

- (void)testNilSubscriptDoesNotPromoteAutocreator {
  Message2 *parent = [Message2 message];
  NSMutableDictionary *autoDict = parent.optionalMessage.mapStringString;
  XCTAssertFalse(parent.hasOptionalMessage);

  // Setting nil via keyed subscript with a nil key must still raise NSInvalidArgumentException
  // without promoting the parent message's has* flag.
  id nilKey = nil;
  XCTAssertThrowsSpecificNamed(autoDict[nilKey] = nil, NSException, NSInvalidArgumentException);
  XCTAssertFalse(parent.hasOptionalMessage);

  // Setting nil via keyed subscript on an unallocated autocreated dictionary is a removal no-op
  // and must not promote the parent message's has* flag.
  autoDict[@"missing"] = nil;
  XCTAssertEqual(autoDict.count, (NSUInteger)0);
  XCTAssertFalse(parent.hasOptionalMessage);

  // Adding an empty dictionary also must not promote the parent has* flag.
  [autoDict addEntriesFromDictionary:@{}];
  XCTAssertFalse(parent.hasOptionalMessage);

  // Setting a real value still promotes the parent, and nil subscript removes it after allocation.
  autoDict[@"k"] = @"v";
  XCTAssertTrue(parent.hasOptionalMessage);
  XCTAssertEqualObjects(parent.optionalMessage.mapStringString[@"k"], @"v");
  autoDict[@"k"] = nil;
  XCTAssertEqual(autoDict.count, (NSUInteger)0);
  XCTAssertNil(parent.optionalMessage.mapStringString[@"k"]);
}

- (void)testAddEmptyEntriesDoesNotPromoteAutocreator {
  id nilDict = nil;
  // NSDictionary-backed typed map (GPBInt32Int32Dictionary).
  {
    Message2 *parent = [Message2 message];
    GPBInt32Int32Dictionary *empty = [[[GPBInt32Int32Dictionary alloc] init] autorelease];
    [parent.optionalMessage.mapInt32Int32 addEntriesFromDictionary:nilDict];
    XCTAssertFalse(parent.hasOptionalMessage);
    [parent.optionalMessage.mapInt32Int32 addEntriesFromDictionary:empty];
    XCTAssertFalse(parent.hasOptionalMessage);

    GPBInt32Int32Dictionary *nonEmpty =
        [[[GPBInt32Int32Dictionary alloc] initWithInt32s:(const int32_t[]){42}
                                                 forKeys:(const int32_t[]){1}
                                                   count:1] autorelease];
    [parent.optionalMessage.mapInt32Int32 addEntriesFromDictionary:nonEmpty];
    XCTAssertTrue(parent.hasOptionalMessage);
    int32_t outVal = 0;
    XCTAssertTrue([parent.optionalMessage.mapInt32Int32 getInt32:&outVal forKey:1]);
    XCTAssertEqual(outVal, 42);
  }
  // Bool-keyed primitive map (GPBBoolBoolDictionary).
  {
    Message2 *parent = [Message2 message];
    GPBBoolBoolDictionary *empty = [[[GPBBoolBoolDictionary alloc] init] autorelease];
    [parent.optionalMessage.mapBoolBool addEntriesFromDictionary:nilDict];
    XCTAssertFalse(parent.hasOptionalMessage);
    [parent.optionalMessage.mapBoolBool addEntriesFromDictionary:empty];
    XCTAssertFalse(parent.hasOptionalMessage);

    GPBBoolBoolDictionary *nonEmpty = [[[GPBBoolBoolDictionary alloc] init] autorelease];
    [nonEmpty setBool:YES forKey:NO];
    [parent.optionalMessage.mapBoolBool addEntriesFromDictionary:nonEmpty];
    XCTAssertTrue(parent.hasOptionalMessage);
    BOOL outVal = NO;
    XCTAssertTrue([parent.optionalMessage.mapBoolBool getBool:&outVal forKey:NO]);
    XCTAssertTrue(outVal);
  }
  // Bool-keyed object map (GPBBoolObjectDictionary).
  {
    TestMapAllTypes *msg = [TestMapAllTypes message];
    GPBBoolObjectDictionary *dict = msg.mapBoolString;
    XCTAssertEqual(dict->_autocreator, msg);
    GPBBoolObjectDictionary *empty = [[[GPBBoolObjectDictionary alloc] init] autorelease];
    [dict addEntriesFromDictionary:nilDict];
    XCTAssertEqual(dict->_autocreator, msg);
    [dict addEntriesFromDictionary:empty];
    XCTAssertEqual(dict->_autocreator, msg);

    GPBBoolObjectDictionary *nonEmpty = [[[GPBBoolObjectDictionary alloc] init] autorelease];
    [nonEmpty setObject:@"v" forKey:YES];
    [dict addEntriesFromDictionary:nonEmpty];
    XCTAssertNil(dict->_autocreator);
    XCTAssertEqualObjects([dict objectForKey:YES], @"v");
  }
  // Bool-keyed enum map (GPBBoolEnumDictionary).
  {
    Message2 *parent = [Message2 message];
    GPBBoolEnumDictionary *empty = [[[GPBBoolEnumDictionary alloc] init] autorelease];
    [parent.optionalMessage.mapBoolEnum addRawEntriesFromDictionary:nilDict];
    XCTAssertFalse(parent.hasOptionalMessage);
    [parent.optionalMessage.mapBoolEnum addRawEntriesFromDictionary:empty];
    XCTAssertFalse(parent.hasOptionalMessage);

    GPBBoolEnumDictionary *nonEmpty = [[[GPBBoolEnumDictionary alloc] init] autorelease];
    [nonEmpty setRawValue:2 forKey:YES];
    [parent.optionalMessage.mapBoolEnum addRawEntriesFromDictionary:nonEmpty];
    XCTAssertTrue(parent.hasOptionalMessage);
    int32_t outVal = 0;
    XCTAssertTrue([parent.optionalMessage.mapBoolEnum getRawValue:&outVal forKey:YES]);
    XCTAssertEqual(outVal, 2);
  }
}

- (void)testBoolFloatAndDoubleDictionaryBitwiseEquality {
  // GPBBoolFloatDictionary: NaN == NaN (same bit pattern), -0.0 != +0.0 on both NO and YES slots.
  BOOL boolKeys[2] = {NO, YES};
  for (size_t i = 0; i < 2; ++i) {
    BOOL key = boolKeys[i];
    GPBBoolFloatDictionary *nanDict = [[[GPBBoolFloatDictionary alloc] init] autorelease];
    [nanDict setFloat:NAN forKey:key];
    GPBBoolFloatDictionary *nanCopy = [[nanDict copy] autorelease];
    XCTAssertEqualObjects(nanDict, nanCopy);

    GPBBoolFloatDictionary *posZero = [[[GPBBoolFloatDictionary alloc] init] autorelease];
    [posZero setFloat:0.0f forKey:key];
    GPBBoolFloatDictionary *negZero = [[[GPBBoolFloatDictionary alloc] init] autorelease];
    [negZero setFloat:-0.0f forKey:key];
    XCTAssertNotEqualObjects(posZero, negZero);

    GPBBoolFloatDictionary *negZeroCopy = [[negZero copy] autorelease];
    XCTAssertEqualObjects(negZero, negZeroCopy);
  }
  // GPBBoolDoubleDictionary: NaN == NaN (same bit pattern), -0.0 != +0.0 on both NO and YES slots.
  for (size_t i = 0; i < 2; ++i) {
    BOOL key = boolKeys[i];
    GPBBoolDoubleDictionary *nanDict = [[[GPBBoolDoubleDictionary alloc] init] autorelease];
    [nanDict setDouble:NAN forKey:key];
    GPBBoolDoubleDictionary *nanCopy = [[nanDict copy] autorelease];
    XCTAssertEqualObjects(nanDict, nanCopy);

    GPBBoolDoubleDictionary *posZero = [[[GPBBoolDoubleDictionary alloc] init] autorelease];
    [posZero setDouble:0.0 forKey:key];
    GPBBoolDoubleDictionary *negZero = [[[GPBBoolDoubleDictionary alloc] init] autorelease];
    [negZero setDouble:-0.0 forKey:key];
    XCTAssertNotEqualObjects(posZero, negZero);

    GPBBoolDoubleDictionary *negZeroCopy = [[negZero copy] autorelease];
    XCTAssertEqualObjects(negZero, negZeroCopy);
  }
}

- (void)testBoolDictionaryDescriptionsIncludeSeparator {
  // Verify empty, single-key (no stray comma), and two-key (", "-separated) formatting.
  {
    GPBBoolUInt32Dictionary *d = [[[GPBBoolUInt32Dictionary alloc] init] autorelease];
    XCTAssertTrue([d.description hasSuffix:@"{ }"], @"%@", d.description);
    [d setUInt32:10 forKey:NO];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 10 }"], @"%@", d.description);
    [d removeUInt32ForKey:NO];
    [d setUInt32:20 forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ YES: 20 }"], @"%@", d.description);
    [d setUInt32:10 forKey:NO];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 10, YES: 20 }"], @"%@", d.description);
  }
  {
    GPBBoolInt32Dictionary *d = [[[GPBBoolInt32Dictionary alloc] init] autorelease];
    [d setInt32:-10 forKey:NO];
    [d setInt32:20 forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: -10, YES: 20 }"], @"%@", d.description);
  }
  {
    GPBBoolUInt64Dictionary *d = [[[GPBBoolUInt64Dictionary alloc] init] autorelease];
    [d setUInt64:10 forKey:NO];
    [d setUInt64:20 forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 10, YES: 20 }"], @"%@", d.description);
  }
  {
    GPBBoolInt64Dictionary *d = [[[GPBBoolInt64Dictionary alloc] init] autorelease];
    [d setInt64:-10 forKey:NO];
    [d setInt64:20 forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: -10, YES: 20 }"], @"%@", d.description);
  }
  {
    GPBBoolBoolDictionary *d = [[[GPBBoolBoolDictionary alloc] init] autorelease];
    [d setBool:NO forKey:NO];
    [d setBool:YES forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 0, YES: 1 }"], @"%@", d.description);
  }
  {
    GPBBoolFloatDictionary *d = [[[GPBBoolFloatDictionary alloc] init] autorelease];
    [d setFloat:1.5f forKey:NO];
    [d setFloat:2.5f forKey:YES];
    XCTAssertTrue([d.description containsString:@"NO: 1.5"], @"%@", d.description);
    XCTAssertTrue([d.description containsString:@", YES: 2.5"], @"%@", d.description);
  }
  {
    GPBBoolDoubleDictionary *d = [[[GPBBoolDoubleDictionary alloc] init] autorelease];
    [d setDouble:1.5 forKey:NO];
    [d setDouble:2.5 forKey:YES];
    XCTAssertTrue([d.description containsString:@"NO: 1.5"], @"%@", d.description);
    XCTAssertTrue([d.description containsString:@", YES: 2.5"], @"%@", d.description);
  }
  {
    GPBBoolObjectDictionary *d = [[[GPBBoolObjectDictionary alloc] init] autorelease];
    XCTAssertTrue([d.description hasSuffix:@"{ }"], @"%@", d.description);
    [d setObject:@"a" forKey:NO];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: a }"], @"%@", d.description);
    [d setObject:@"b" forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: a, YES: b }"], @"%@", d.description);
  }
  {
    GPBBoolEnumDictionary *d = [[[GPBBoolEnumDictionary alloc] init] autorelease];
    XCTAssertTrue([d.description hasSuffix:@"{ }"], @"%@", d.description);
    [d setRawValue:1 forKey:NO];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 1 }"], @"%@", d.description);
    [d setRawValue:2 forKey:YES];
    XCTAssertTrue([d.description hasSuffix:@"{ NO: 1, YES: 2 }"], @"%@", d.description);
  }
}

- (void)testFloatAndDoubleMapTextFormatRoundTrip {
  const float kLossyFloat = 1234567.0f;
  const float kNextAfterFloat = nextafterf(1.0f, 2.0f);
  const double kLossyDouble = nextafter(1.0, 2.0);
  const double kPreciseDouble = 1234567890123456.0;

  // NSDictionary-backed float/double maps (int32 and string keys).
  {
    TestMapAllTypes *msg = [TestMapAllTypes message];
    [msg.mapInt32Float setFloat:0.1f forKey:1];
    [msg.mapInt32Float setFloat:kLossyFloat forKey:2];
    [msg.mapStringFloat setFloat:kNextAfterFloat forKey:@"next"];
    [msg.mapInt32Double setDouble:0.2 forKey:1];
    [msg.mapInt32Double setDouble:kLossyDouble forKey:2];
    [msg.mapStringDouble setDouble:kPreciseDouble forKey:@"precise"];

    NSString *text = GPBTextFormatForMessage(msg, nil);
    XCTAssertTrue([text containsString:@"  key: 1\n  value: 0.1\n"], @"%@", text);
    XCTAssertTrue([text containsString:@"  key: 1\n  value: 0.2\n"], @"%@", text);

    BOOL sawLossyFloat = NO;
    BOOL sawNextAfterFloat = NO;
    BOOL sawLossyDouble = NO;
    BOOL sawPreciseDouble = NO;
    NSArray<NSString *> *lines = [text componentsSeparatedByString:@"\n"];
    for (NSUInteger i = 0; i + 2 < lines.count; ++i) {
      if ([lines[i] isEqualToString:@"map_int32_float {"] &&
          [lines[i + 1] isEqualToString:@"  key: 2"]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtof_l([valStr UTF8String], NULL, NULL), kLossyFloat, @"%@", lines[i + 2]);
        sawLossyFloat = YES;
      } else if ([lines[i] isEqualToString:@"map_string_float {"] &&
                 [lines[i + 1] isEqualToString:@"  key: \"next\""]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtof_l([valStr UTF8String], NULL, NULL), kNextAfterFloat, @"%@",
                       lines[i + 2]);
        sawNextAfterFloat = YES;
      } else if ([lines[i] isEqualToString:@"map_int32_double {"] &&
                 [lines[i + 1] isEqualToString:@"  key: 2"]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtod_l([valStr UTF8String], NULL, NULL), kLossyDouble, @"%@",
                       lines[i + 2]);
        sawLossyDouble = YES;
      } else if ([lines[i] isEqualToString:@"map_string_double {"] &&
                 [lines[i + 1] isEqualToString:@"  key: \"precise\""]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtod_l([valStr UTF8String], NULL, NULL), kPreciseDouble, @"%@",
                       lines[i + 2]);
        sawPreciseDouble = YES;
      }
    }
    XCTAssertTrue(sawLossyFloat, @"%@", text);
    XCTAssertTrue(sawNextAfterFloat, @"%@", text);
    XCTAssertTrue(sawLossyDouble, @"%@", text);
    XCTAssertTrue(sawPreciseDouble, @"%@", text);
  }

  // Bool-keyed float/double maps (GPBBoolFloatDictionary / GPBBoolDoubleDictionary).
  {
    TestMapAllTypes *msg = [TestMapAllTypes message];
    [msg.mapBoolFloat setFloat:0.1f forKey:NO];
    [msg.mapBoolFloat setFloat:kNextAfterFloat forKey:YES];
    [msg.mapBoolDouble setDouble:0.2 forKey:NO];
    [msg.mapBoolDouble setDouble:kLossyDouble forKey:YES];

    NSString *text = GPBTextFormatForMessage(msg, nil);
    XCTAssertTrue([text containsString:@"  key: false\n  value: 0.1\n"], @"%@", text);
    XCTAssertTrue([text containsString:@"  key: false\n  value: 0.2\n"], @"%@", text);

    BOOL sawBoolFloat = NO;
    BOOL sawBoolDouble = NO;
    NSArray<NSString *> *lines = [text componentsSeparatedByString:@"\n"];
    for (NSUInteger i = 0; i + 2 < lines.count; ++i) {
      if ([lines[i] isEqualToString:@"map_bool_float {"] &&
          [lines[i + 1] isEqualToString:@"  key: true"]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtof_l([valStr UTF8String], NULL, NULL), kNextAfterFloat, @"%@",
                       lines[i + 2]);
        sawBoolFloat = YES;
      } else if ([lines[i] isEqualToString:@"map_bool_double {"] &&
                 [lines[i + 1] isEqualToString:@"  key: true"]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtod_l([valStr UTF8String], NULL, NULL), kLossyDouble, @"%@",
                       lines[i + 2]);
        sawBoolDouble = YES;
      }
    }
    XCTAssertTrue(sawBoolFloat, @"%@", text);
    XCTAssertTrue(sawBoolDouble, @"%@", text);
  }

  // Non-finite float/double map values format cleanly.
  {
    TestMapAllTypes *msg = [TestMapAllTypes message];
    [msg.mapInt32Float setFloat:INFINITY forKey:1];
    [msg.mapInt32Double setDouble:-INFINITY forKey:2];
    [msg.mapBoolFloat setFloat:NAN forKey:NO];
    [msg.mapBoolDouble setDouble:INFINITY forKey:YES];

    NSString *text = GPBTextFormatForMessage(msg, nil);
    XCTAssertTrue([text containsString:@"map_int32_float {\n  key: 1\n  value: inf\n}"], @"%@",
                  text);
    XCTAssertTrue([text containsString:@"map_int32_double {\n  key: 2\n  value: -inf\n}"], @"%@",
                  text);
    XCTAssertTrue([text containsString:@"map_bool_float {\n  key: false\n  value: nan\n}"], @"%@",
                  text);
    XCTAssertTrue([text containsString:@"map_bool_double {\n  key: true\n  value: inf\n}"], @"%@",
                  text);
  }
}

- (void)testFloatAndDoubleMapTextFormatLocaleIndependence {
  char *savedLocale = setlocale(LC_NUMERIC, NULL);
  NSString *savedLocaleCopy = savedLocale ? [NSString stringWithUTF8String:savedLocale] : nil;
  @try {
    if (setlocale(LC_NUMERIC, "de_DE.UTF-8") == NULL &&
        setlocale(LC_NUMERIC, "fr_FR.UTF-8") == NULL) {
      XCTSkip(@"No comma-decimal LC_NUMERIC locale available on host");
    }
    const float kNextAfterFloat = nextafterf(1.0f, 2.0f);
    const double kLossyDouble = nextafter(1.0, 2.0);

    TestMapAllTypes *msg = [TestMapAllTypes message];
    [msg.mapInt32Float setFloat:0.1f forKey:1];
    [msg.mapStringDouble setDouble:kLossyDouble forKey:@"d"];
    [msg.mapBoolFloat setFloat:kNextAfterFloat forKey:YES];
    [msg.mapBoolDouble setDouble:0.2 forKey:NO];

    NSString *text = GPBTextFormatForMessage(msg, nil);
    XCTAssertFalse([text containsString:@","], @"%@", text);
    XCTAssertTrue([text containsString:@"map_int32_float {\n  key: 1\n  value: 0.1\n}"], @"%@",
                  text);
    XCTAssertTrue([text containsString:@"map_bool_double {\n  key: false\n  value: 0.2\n}"], @"%@",
                  text);

    BOOL sawStringDouble = NO;
    BOOL sawBoolFloat = NO;
    NSArray<NSString *> *lines = [text componentsSeparatedByString:@"\n"];
    for (NSUInteger i = 0; i + 2 < lines.count; ++i) {
      if ([lines[i] isEqualToString:@"map_string_double {"] &&
          [lines[i + 1] isEqualToString:@"  key: \"d\""]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtod_l([valStr UTF8String], NULL, NULL), kLossyDouble, @"%@",
                       lines[i + 2]);
        sawStringDouble = YES;
      } else if ([lines[i] isEqualToString:@"map_bool_float {"] &&
                 [lines[i + 1] isEqualToString:@"  key: true"]) {
        NSString *valStr = [lines[i + 2] substringFromIndex:[@"  value: " length]];
        XCTAssertEqual(strtof_l([valStr UTF8String], NULL, NULL), kNextAfterFloat, @"%@",
                       lines[i + 2]);
        sawBoolFloat = YES;
      }
    }
    XCTAssertTrue(sawStringDouble, @"%@", text);
    XCTAssertTrue(sawBoolFloat, @"%@", text);
  } @finally {
    if (savedLocaleCopy) {
      setlocale(LC_NUMERIC, [savedLocaleCopy UTF8String]);
    }
  }
}

- (void)testInitWithCapacity {
  // Verify NSDictionary-backed dictionary classes accept zero and non-zero capacities while
  // starting empty and supporting subsequent insertions.
  {
    GPBInt32Int32Dictionary *empty = [[GPBInt32Int32Dictionary alloc] initWithCapacity:0];
    XCTAssertEqual(empty.count, (NSUInteger)0);
    [empty setInt32:42 forKey:1];
    int32_t outVal = 0;
    XCTAssertTrue([empty getInt32:&outVal forKey:1]);
    XCTAssertEqual(outVal, 42);
    [empty release];

    GPBInt32Int32Dictionary *presized = [[GPBInt32Int32Dictionary alloc] initWithCapacity:64];
    XCTAssertEqual(presized.count, (NSUInteger)0);
    for (int32_t i = 0; i < 64; ++i) {
      [presized setInt32:(i * 3) forKey:i];
    }
    XCTAssertEqual(presized.count, (NSUInteger)64);
    XCTAssertTrue([presized getInt32:&outVal forKey:63]);
    XCTAssertEqual(outVal, 189);
    [presized release];
  }
  {
    GPBStringInt32Dictionary *strDict = [[GPBStringInt32Dictionary alloc] initWithCapacity:32];
    XCTAssertEqual(strDict.count, (NSUInteger)0);
    [strDict setInt32:7 forKey:@"k"];
    int32_t outVal = 0;
    XCTAssertTrue([strDict getInt32:&outVal forKey:@"k"]);
    XCTAssertEqual(outVal, 7);
    [strDict release];
  }
  {
    GPBUInt64ObjectDictionary *objDict = [[GPBUInt64ObjectDictionary alloc] initWithCapacity:16];
    XCTAssertEqual(objDict.count, (NSUInteger)0);
    [objDict setObject:@"v" forKey:99ULL];
    XCTAssertEqualObjects([objDict objectForKey:99ULL], @"v");
    [objDict release];
  }
  {
    GPBInt32EnumDictionary *enumDict =
        [[GPBInt32EnumDictionary alloc] initWithValidationFunction:NULL capacity:16];
    XCTAssertEqual(enumDict.count, (NSUInteger)0);
    [enumDict setRawValue:5 forKey:1];
    int32_t outVal = 0;
    XCTAssertTrue([enumDict getRawValue:&outVal forKey:1]);
    XCTAssertEqual(outVal, 5);
    [enumDict release];
  }
}

- (void)testReadEntryOmitted64BitKeyAndValueDefaults {
  NSData * (^buildEntry)(void (^)(GPBCodedOutputStream *)) =
      ^NSData *(void (^writer)(GPBCodedOutputStream *)) {
        NSOutputStream *rawOut = [NSOutputStream outputStreamToMemory];
        GPBCodedOutputStream *stream = [[GPBCodedOutputStream alloc] initWithOutputStream:rawOut];
        writer(stream);
        [stream flush];
        [stream release];
        return [rawOut propertyForKey:NSStreamDataWrittenToMemoryStreamKey];
      };

  NSData * (^wrapMapEntry)(int32_t, NSData *) = ^NSData *(int32_t fieldNumber, NSData *entryData) {
    return buildEntry(^(GPBCodedOutputStream *s) {
      [s writeBytes:fieldNumber value:entryData];
    });
  };

  // Omitted key or omitted value entries default the missing 64-bit scalar to zero.
  {
    const int64_t kInt64Key = 0x0FEDCBA987654321LL;
    const int64_t kInt64Val = 0x123456789ABCDEF0LL;
    const uint64_t kUInt64Key = 0x123456789ABCDEF0ULL;
    const uint64_t kUInt64Val = 0xFEDCBA9876543210ULL;
    const int64_t kDoubleKey = 42LL;
    const double kDoubleVal = 3.25;

    NSMutableData *wire = [NSMutableData data];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Int64,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeInt64:2 value:kInt64Val];
                                  }))];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Int64,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeInt64:1 value:kInt64Key];
                                  }))];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapUint64Uint64,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeUInt64:2 value:kUInt64Val];
                                  }))];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapUint64Uint64,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeUInt64:1 value:kUInt64Key];
                                  }))];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Double,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeDouble:2 value:kDoubleVal];
                                  }))];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Double,
                                  buildEntry(^(GPBCodedOutputStream *s) {
                                    [s writeInt64:1 value:kDoubleKey];
                                  }))];

    NSError *error = nil;
    TestMapAllTypes *msg = [TestMapAllTypes parseFromData:wire error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);

    int64_t outInt64 = -1;
    XCTAssertEqual(msg.mapInt64Int64.count, (NSUInteger)2);
    XCTAssertTrue([msg.mapInt64Int64 getInt64:&outInt64 forKey:0LL]);
    XCTAssertEqual(outInt64, kInt64Val);
    outInt64 = -1;
    XCTAssertTrue([msg.mapInt64Int64 getInt64:&outInt64 forKey:kInt64Key]);
    XCTAssertEqual(outInt64, 0LL);

    uint64_t outUInt64 = 1ULL;
    XCTAssertEqual(msg.mapUint64Uint64.count, (NSUInteger)2);
    XCTAssertTrue([msg.mapUint64Uint64 getUInt64:&outUInt64 forKey:0ULL]);
    XCTAssertEqual(outUInt64, kUInt64Val);
    outUInt64 = 1ULL;
    XCTAssertTrue([msg.mapUint64Uint64 getUInt64:&outUInt64 forKey:kUInt64Key]);
    XCTAssertEqual(outUInt64, 0ULL);

    double outDouble = -1.0;
    XCTAssertEqual(msg.mapInt64Double.count, (NSUInteger)2);
    XCTAssertTrue([msg.mapInt64Double getDouble:&outDouble forKey:0LL]);
    XCTAssertEqual(outDouble, kDoubleVal);
    outDouble = -1.0;
    XCTAssertTrue([msg.mapInt64Double getDouble:&outDouble forKey:kDoubleKey]);
    XCTAssertEqual(outDouble, 0.0);
    XCTAssertEqual(signbit(outDouble), 0);
  }

  // Empty map entries (both key and value omitted) default both 64-bit scalars to zero.
  {
    NSData *emptyEntry = [NSData data];
    NSMutableData *wire = [NSMutableData data];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Int64, emptyEntry)];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapUint64Uint64, emptyEntry)];
    [wire appendData:wrapMapEntry(TestMapAllTypes_FieldNumber_MapInt64Double, emptyEntry)];

    NSError *error = nil;
    TestMapAllTypes *msg = [TestMapAllTypes parseFromData:wire error:&error];
    XCTAssertNotNil(msg);
    XCTAssertNil(error);

    int64_t outInt64 = -1;
    XCTAssertEqual(msg.mapInt64Int64.count, (NSUInteger)1);
    XCTAssertTrue([msg.mapInt64Int64 getInt64:&outInt64 forKey:0LL]);
    XCTAssertEqual(outInt64, 0LL);

    uint64_t outUInt64 = 1ULL;
    XCTAssertEqual(msg.mapUint64Uint64.count, (NSUInteger)1);
    XCTAssertTrue([msg.mapUint64Uint64 getUInt64:&outUInt64 forKey:0ULL]);
    XCTAssertEqual(outUInt64, 0ULL);

    double outDouble = -1.0;
    XCTAssertEqual(msg.mapInt64Double.count, (NSUInteger)1);
    XCTAssertTrue([msg.mapInt64Double getDouble:&outDouble forKey:0LL]);
    XCTAssertEqual(outDouble, 0.0);
    XCTAssertEqual(signbit(outDouble), 0);
  }
}

@end
