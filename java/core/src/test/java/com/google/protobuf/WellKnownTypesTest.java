// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import com.google.protobuf.compiler.PluginProtos;
import com.google.protobuf.test.TestWellKnownTypes;
import junit.framework.TestCase;

/**
 * This test ensures that well-known types and built-in runtime protos are included in the protobuf
 * Java full and lite runtime libraries.
 */
public class WellKnownTypesTest extends TestCase {
  public void testWellKnownTypes() {
    // The test passes if it compiles.
    TestWellKnownTypes message = TestWellKnownTypes.newBuilder().build();
    assertEquals(0, message.getAnyField().getSerializedSize());
    assertEquals(0, message.getApiField().getSerializedSize());
    assertEquals(0, message.getDurationField().getSerializedSize());
    assertEquals(0, message.getEmptyField().getSerializedSize());
    assertEquals(0, message.getFieldMaskField().getSerializedSize());
    assertEquals(0, message.getSourceContextField().getSerializedSize());
    assertEquals(0, message.getStructField().getSerializedSize());
    assertEquals(0, message.getTimestampField().getSerializedSize());
    assertEquals(0, message.getTypeField().getSerializedSize());
    assertEquals(0, message.getInt32Field().getSerializedSize());
    assertEquals(0, DescriptorProtos.FileDescriptorProto.newBuilder().build().getSerializedSize());
    assertEquals(0, JavaFeaturesProto.JavaFeatures.newBuilder().build().getSerializedSize());
    assertEquals(
        0, PluginProtos.CodeGeneratorRequest.newBuilder().build().getSerializedSize());
    assertEquals(
        0, PluginProtos.CodeGeneratorResponse.newBuilder().build().getSerializedSize());
    assertEquals(0, PluginProtos.Version.newBuilder().build().getSerializedSize());
  }
}
