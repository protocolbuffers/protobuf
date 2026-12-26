// Protocol Buffers - Google's data interchange format
// Copyright 2015 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#import "GPBArray.h"

#import "GPBMessage.h"

// @@protoc_objc_exemplar: GPBArray_PackagePrivate.h:array_extras(Int32)
#pragma mark - Int32

@interface GPBInt32Array () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  int32_t *_values;
}
@end
// @@protoc_objc_exemplar_end

// @@protoc_objc_autogen: GPBArray_PackagePrivate.h:array_extras
// This block of code is generated, do not edit it directly.

#pragma mark - UInt32

@interface GPBUInt32Array () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  uint32_t *_values;
}
@end

#pragma mark - Int64

@interface GPBInt64Array () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  int64_t *_values;
}
@end

#pragma mark - UInt64

@interface GPBUInt64Array () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  uint64_t *_values;
}
@end

#pragma mark - Float

@interface GPBFloatArray () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  float *_values;
}
@end

#pragma mark - Double

@interface GPBDoubleArray () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  double *_values;
}
@end

#pragma mark - Bool

@interface GPBBoolArray () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  BOOL *_values;
}
@end

#pragma mark - Enum

@interface GPBEnumArray () {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
  NSUInteger _capacity;
  int32_t *_values;
}
@end
// @@protoc_objc_autogen_end

#pragma mark - NSArray Subclass

@interface GPBAutocreatedArray : NSMutableArray {
 @package
  GPB_UNSAFE_UNRETAINED GPBMessage *_autocreator;
}
@end
