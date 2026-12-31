// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

/**
 * These APIs are restricted to test-only targets, and are suitable for test purposes where it is
 * impractical to compare protos directly via ProtoTruth (e.g. log output).
 */
public final class UnredactedDebugFormatForTest {

  private static final TextFormat.Printer MULTILINE_PRINTER =
      TextFormat.printer()
          .usingRecursionLimitBehavior(
              TextFormat.Printer.RecursionLimitBehavior.CONTINUE_WITHOUT_EXPANSION);
  private static final TextFormat.Printer SINGLE_LINE_PRINTER =
      MULTILINE_PRINTER.emittingSingleLine(true);

  private UnredactedDebugFormatForTest() {}

  /** Like {@code TextFormat.printer().printToString(message)}, but for test assertion purposes. */
  public static String unredactedMultilineString(MessageOrBuilder message) {
    return MULTILINE_PRINTER.printToString(
        message, TextFormat.Printer.FieldReporterLevel.TEXT_GENERATOR);
  }

  /** Like {@code TextFormat.printer().printToString(fields)}, but for test assertion purposes. */
  public static String unredactedMultilineString(UnknownFieldSet fields) {
    return MULTILINE_PRINTER.printToString(fields);
  }

  /**
   * Like {@code TextFormat.printer().emittingSingleLine(true).printToString(message)}, but for test
   * assertion purposes.
   */
  public static String unredactedSingleLineString(MessageOrBuilder message) {
    return SINGLE_LINE_PRINTER.printToString(
        message, TextFormat.Printer.FieldReporterLevel.TEXT_GENERATOR);
  }

  /**
   * Like {@code TextFormat.printer().emittingSingleLine(true).printToString(fields)}, but for test
   * assertion purposes.
   */
  public static String unredactedSingleLineString(UnknownFieldSet fields) {
    return SINGLE_LINE_PRINTER.printToString(fields);
  }

  /**
   * Return object.toString() with the guarantee that any Protobuf Message.toString() invoked under
   * this call always returns TextFormat (except for Message.toString() calls that are also under
   * ProtobufToStringOutput.callWithDebugFormat). This is particularly useful for toString calls on
   * objects that contain Protobuf messages (e.g collections) and existing code expects toString()
   * on these objects to contain Message.toString() outputs in TextFormat.
   */
  public static String unredactedToString(Object object) {
    return LegacyUnredactedTextFormat.legacyUnredactedToString(object);
  }

  /**
   * Return String.valueOf() with the guarantee that any Protobuf Message.toString() invoked under
   * this call always returns TextFormat (except for Message.toString() calls that are also under
   * ProtobufToStringOutput.callWithDebugFormat). This is particularly useful for explicit and
   * implicit String.valueOf() calls on objects that contain Protobuf messages (e.g collections) and
   * may be null, and existing code expects toString() on these objects to contain
   * Message.toString() outputs in TextFormat.
   */
  public static String unredactedStringValueOf(
          Object object) {
    return LegacyUnredactedTextFormat.legacyUnredactedStringValueOf(object);
  }

  /**
   * Map each element in an {@code Iterable<T>} to {@code Iterable<String>} using
   * unredactedStringValueOf. This is a useful shortcut for callers that operate on an Iterable of
   * objects.
   */
  public static Iterable<String> unredactedToStringList(
          Iterable<?> iterable) {
    return LegacyUnredactedTextFormat.legacyUnredactedToStringList(iterable);
  }

  /**
   * Map each element in an Object[] to String using unredactedStringValueOf. This is a useful
   * shortcut for callers that operate on an Object[] of objects.
   */
  public static String[] unredactedToStringArray(
          Object[] objects) {
    return LegacyUnredactedTextFormat.legacyUnredactedToStringArray(objects);
  }
}
