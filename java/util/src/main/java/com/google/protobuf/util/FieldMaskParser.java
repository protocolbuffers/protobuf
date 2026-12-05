// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf.util;

import com.google.errorprone.annotations.CanIgnoreReturnValue;
import com.google.protobuf.ByteString;
import com.google.protobuf.CodedInputStream;
import com.google.protobuf.CodedOutputStream;
import com.google.protobuf.Descriptors.Descriptor;
import com.google.protobuf.Descriptors.FieldDescriptor;
import com.google.protobuf.Descriptors.OneofDescriptor;
import com.google.protobuf.ExtensionRegistryLite;
import com.google.protobuf.FieldMask;
import com.google.protobuf.InvalidProtocolBufferException;
import com.google.protobuf.Message;
import com.google.protobuf.Parser;
import com.google.protobuf.WireFormat;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Deque;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import javax.annotation.Nullable;

/**
 * Parses only the fields selected by a {@link FieldMask} out of serialized protocol buffer data.
 *
 * <p>The result is the same message that parsing the whole input and then keeping only the selected
 * fields would produce, but the unselected fields are skipped on the wire instead of being parsed.
 * A {@code FieldMaskParser} works in two steps:
 *
 * <ol>
 *   <li>It scans the input once and copies the wire bytes of every selected field into a compact
 *       buffer, skipping everything else without decoding it.
 *   <li>It parses that compact buffer with the message's own generated parser.
 * </ol>
 *
 * <p>Because the second step is the regular generated parser, every field type, packed and unpacked
 * encodings, closed enums, maps, groups, lazy fields and extensions inside wholly selected fields
 * behave exactly as they do for a regular parse.
 *
 * <p>A path {@code a} selects field {@code a} in its entirety, including any unknown fields inside
 * it. A path {@code a.b} selects field {@code b} of message field {@code a}; if {@code a} is a
 * repeated message field, {@code b} is kept in every element (extending {@link FieldMaskUtil}).
 * Paths cannot descend into map fields.
 *
 * <p>If the mask selects some but not all members of a oneof, the parser falls back to parsing the
 * whole message and copying the selected fields, because parsing one member of a oneof clears the
 * others and skipping members would change the result.
 *
 * <p>Differences from parsing everything and then applying the mask:
 *
 * <ul>
 *   <li>When no oneof is partially selected, unselected fields are only skipped, not validated:
 *       malformed data or invalid UTF-8 inside an unselected field is not reported. (When a mask
 *       partially selects a oneof, the whole message is parsed before copying selected fields, so
 *       unselected fields are validated and unknown fields inside partially selected paths are not
 *       copied.)
 *   <li>A selected value that a regular parse stores as an unknown field (for example an unknown
 *       value of a closed enum) may be kept as an unknown field of the result.
 *   <li>The result is never checked for missing required fields, since unselected required fields
 *       are expected to be missing.
 * </ul>
 *
 * <p>Instances are immutable and safe to share between threads. Create them once per mask and reuse
 * them.
 */
public final class FieldMaskParser<T extends Message> {
  /** Nesting limit for groups and selected submessages, matching {@link CodedInputStream}. */
  private static final int RECURSION_LIMIT = 100;

  private static final int INITIAL_BUFFER_SIZE = 128;

  private final Parser<T> parser;
  private final Node root;

  /** Whether the mask selects some but not all members of a oneof anywhere. */
  private final boolean hasPartialOneof;

  private FieldMaskParser(Parser<T> parser, Node root, boolean hasPartialOneof) {
    this.parser = parser;
    this.root = root;
    this.hasPartialOneof = hasPartialOneof;
  }

  /**
   * Creates a parser for messages of the same type as {@code defaultInstance} that keeps only the
   * fields selected by {@code mask}.
   *
   * @throws IllegalArgumentException if a path in {@code mask} does not name a field, or descends
   *     into a field that is not a message or is a map
   */
  public static <T extends Message> FieldMaskParser<T> create(T defaultInstance, FieldMask mask) {
    @SuppressWarnings("unchecked") // The parser of a T produces Ts.
    Parser<T> parser = (Parser<T>) defaultInstance.getParserForType();
    Descriptor descriptor = defaultInstance.getDescriptorForType();
    PathTree tree = new PathTree();
    for (String path : mask.getPathsList()) {
      tree.add(descriptor, path);
    }
    return new FieldMaskParser<>(parser, Node.compile(tree), tree.hasPartialOneof(descriptor));
  }

  public T parse(byte[] data) throws InvalidProtocolBufferException {
    return parse(data, 0, data.length, ExtensionRegistryLite.getEmptyRegistry());
  }

  public T parse(byte[] data, ExtensionRegistryLite extensionRegistry)
      throws InvalidProtocolBufferException {
    return parse(data, 0, data.length, extensionRegistry);
  }

  public T parse(byte[] data, int offset, int length, ExtensionRegistryLite extensionRegistry)
      throws InvalidProtocolBufferException {
    if (offset < 0 || length < 0 || offset > data.length - length) {
      throw new IndexOutOfBoundsException(
          "offset " + offset + ", length " + length + ", array length " + data.length);
    }
    if (hasPartialOneof) {
      return copySelected(parser.parsePartialFrom(data, offset, length, extensionRegistry));
    }
    ArrayFilter filter = new ArrayFilter(data, offset, offset + length);
    filter.filterMessage(root, /* endGroupTag= */ 0, /* depth= */ 0);
    return parser.parsePartialFrom(filter.out, 0, filter.outPos, extensionRegistry);
  }

  public T parse(ByteString data) throws InvalidProtocolBufferException {
    return parse(data, ExtensionRegistryLite.getEmptyRegistry());
  }

  public T parse(ByteString data, ExtensionRegistryLite extensionRegistry)
      throws InvalidProtocolBufferException {
    if (hasPartialOneof) {
      return copySelected(parser.parsePartialFrom(data, extensionRegistry));
    }
    return parse(data.toByteArray(), extensionRegistry);
  }

  /** Whether parsing falls back to parsing the whole message. */
  boolean parsesWholeMessage() {
    return hasPartialOneof;
  }

  private T copySelected(T message) {
    Message.Builder rootBuilder = message.newBuilderForType();
    copySelectedFields(message, rootBuilder, root);
    @SuppressWarnings("unchecked") // A builder for a T builds Ts.
    T result = (T) rootBuilder.buildPartial();
    return result;
  }

  /** Frame for iterative {@link #copySelectedFields} traversal without JVM stack recursion. */
  private static final class CopyFrame {
    final Message source;
    final Message.Builder target;
    final Node node;
    @Nullable final Message.Builder parentTarget;
    @Nullable final FieldDescriptor parentField;
    int fieldIndex;
    int repeatedIndex;

    CopyFrame(
        Message source,
        Message.Builder target,
        Node node,
        @Nullable Message.Builder parentTarget,
        @Nullable FieldDescriptor parentField) {
      this.source = source;
      this.target = target;
      this.node = node;
      this.parentTarget = parentTarget;
      this.parentField = parentField;
    }
  }

  /** Copies the fields of {@code rootSource} selected by {@code rootNode} to {@code rootTarget}. */
  private static void copySelectedFields(
      Message rootSource, Message.Builder rootTarget, Node rootNode) {
    Deque<CopyFrame> stack = new ArrayDeque<>();
    stack.addLast(new CopyFrame(rootSource, rootTarget, rootNode, null, null));
    while (!stack.isEmpty()) {
      CopyFrame frame = stack.peekLast();
      if (frame.fieldIndex == frame.node.fields.length) {
        stack.removeLast();
        if (frame.parentTarget != null && frame.parentField != null) {
          Object built = frame.target.buildPartial();
          if (frame.parentField.isRepeated()) {
            frame.parentTarget.addRepeatedField(frame.parentField, built);
          } else {
            frame.parentTarget.setField(frame.parentField, built);
          }
        }
        continue;
      }
      FieldDescriptor field = frame.node.fields[frame.fieldIndex];
      Node child = frame.node.fieldChildren[frame.fieldIndex];
      if (child == null) {
        if (field.isRepeated()) {
          for (int j = 0, count = frame.source.getRepeatedFieldCount(field); j < count; j++) {
            frame.target.addRepeatedField(field, frame.source.getRepeatedField(field, j));
          }
        } else if (frame.source.hasField(field)) {
          frame.target.setField(field, frame.source.getField(field));
        }
        frame.fieldIndex++;
      } else if (field.isRepeated()) {
        int count = frame.source.getRepeatedFieldCount(field);
        if (frame.repeatedIndex < count) {
          Message element = (Message) frame.source.getRepeatedField(field, frame.repeatedIndex++);
          stack.addLast(
              new CopyFrame(
                  element, frame.target.newBuilderForField(field), child, frame.target, field));
        } else {
          frame.repeatedIndex = 0;
          frame.fieldIndex++;
        }
      } else {
        frame.fieldIndex++;
        if (frame.source.hasField(field)) {
          Message subMessage = (Message) frame.source.getField(field);
          stack.addLast(
              new CopyFrame(
                  subMessage, frame.target.newBuilderForField(field), child, frame.target, field));
        }
      }
    }
  }

  /** Mutable tree of field paths, used to build the immutable {@link Node} tree. */
  private static final class PathTree {
    /** Selected fields. A null value selects the whole field. */
    final Map<FieldDescriptor, PathTree> children = new LinkedHashMap<>();

    void add(Descriptor descriptor, String path) {
      PathTree tree = this;
      String[] parts = path.split("\\.", -1);
      for (int i = 0; ; i++) {
        FieldDescriptor field = descriptor.findFieldByName(parts[i]);
        if (field == null) {
          throw new IllegalArgumentException(
              "Invalid field path \"" + path + "\" for " + descriptor.getFullName());
        }
        if (i == parts.length - 1) {
          if (tree != null) {
            tree.children.put(field, null);
          }
          return;
        }
        if (field.getJavaType() != FieldDescriptor.JavaType.MESSAGE || field.isMapField()) {
          throw new IllegalArgumentException(
              "Invalid field path \""
                  + path
                  + "\": cannot select fields of "
                  + field.getFullName());
        }
        if (tree != null) {
          if (tree.children.containsKey(field)) {
            // If null, the whole field is already selected, but continue validating sub-segments.
            tree = tree.children.get(field);
          } else {
            PathTree child = new PathTree();
            tree.children.put(field, child);
            tree = child;
          }
        }
        descriptor = field.getMessageType();
      }
    }

    /** Whether this tree selects some but not all members of a oneof at any depth. */
    boolean hasPartialOneof(Descriptor rootDescriptor) {
      Deque<Descriptor> descStack = new ArrayDeque<>();
      Deque<PathTree> treeStack = new ArrayDeque<>();
      descStack.addLast(rootDescriptor);
      treeStack.addLast(this);
      while (!treeStack.isEmpty()) {
        Descriptor descriptor = descStack.removeLast();
        PathTree tree = treeStack.removeLast();
        for (OneofDescriptor oneof : descriptor.getRealOneofs()) {
          int selected = 0;
          for (FieldDescriptor field : oneof.getFields()) {
            if (tree.children.containsKey(field)) {
              selected++;
            }
          }
          if (selected > 0 && selected < oneof.getFieldCount()) {
            return true;
          }
        }
        for (Map.Entry<FieldDescriptor, PathTree> entry : tree.children.entrySet()) {
          PathTree subtree = entry.getValue();
          if (subtree != null) {
            descStack.addLast(entry.getKey().getMessageType());
            treeStack.addLast(subtree);
          }
        }
      }
      return false;
    }
  }

  /** Immutable, pre-compiled selection of the fields of one message type. */
  private static final class Node {
    static final int SKIP = 0;
    static final int COPY = 1;
    static final int RECURSE = 2;

    // Actions for field numbers below 64 as bit sets, and for larger field numbers as a sorted
    // array of field numbers with parallel actions.
    private final long copyBits;
    private final long recurseBits;
    private final int[] highNumbers;
    private final byte[] highActions;

    // All selected fields, with the child node of each field that has a sub-mask (else null).
    final FieldDescriptor[] fields;
    final Node[] fieldChildren;

    // Fields with a sub-mask, sorted by field number, with the wire type that a regular parser
    // expects for each.
    private final int[] childNumbers;
    private final Node[] children;
    private final int[] childWireTypes;

    static Node compile(PathTree root) {
      List<PathTree> order = new ArrayList<>();
      Deque<PathTree> stack = new ArrayDeque<>();
      stack.addLast(root);
      while (!stack.isEmpty()) {
        PathTree current = stack.removeLast();
        order.add(current);
        for (PathTree child : current.children.values()) {
          if (child != null) {
            stack.addLast(child);
          }
        }
      }
      IdentityHashMap<PathTree, Node> compiled = new IdentityHashMap<>(order.size());
      for (int i = order.size() - 1; i >= 0; i--) {
        PathTree current = order.get(i);
        compiled.put(current, new Node(current.children, compiled));
      }
      Node rootNode = compiled.get(root);
      if (rootNode == null) {
        throw new IllegalStateException("Missing compiled root node");
      }
      return rootNode;
    }

    private Node(Map<FieldDescriptor, PathTree> selection, Map<PathTree, Node> compiledNodes) {
      int size = selection.size();
      fields = selection.keySet().toArray(new FieldDescriptor[0]);
      fieldChildren = new Node[size];
      long copyBits = 0;
      long recurseBits = 0;
      List<FieldDescriptor> high = new ArrayList<>();
      List<Integer> childIndices = new ArrayList<>();
      for (int i = 0; i < size; i++) {
        FieldDescriptor field = fields[i];
        PathTree subtree = selection.get(field);
        if (subtree != null) {
          Node childNode = compiledNodes.get(subtree);
          fieldChildren[i] = childNode;
          childIndices.add(i);
        }
        int number = field.getNumber();
        if (number >= 64) {
          high.add(field);
        } else if (subtree != null) {
          recurseBits |= 1L << number;
        } else {
          copyBits |= 1L << number;
        }
      }
      this.copyBits = copyBits;
      this.recurseBits = recurseBits;
      high.sort((a, b) -> Integer.compare(a.getNumber(), b.getNumber()));
      highNumbers = new int[high.size()];
      highActions = new byte[high.size()];
      for (int i = 0; i < high.size(); i++) {
        highNumbers[i] = high.get(i).getNumber();
        highActions[i] = (byte) (selection.get(high.get(i)) == null ? COPY : RECURSE);
      }
      childIndices.sort((a, b) -> Integer.compare(fields[a].getNumber(), fields[b].getNumber()));
      childNumbers = new int[childIndices.size()];
      children = new Node[childIndices.size()];
      childWireTypes = new int[childIndices.size()];
      for (int i = 0; i < childIndices.size(); i++) {
        int index = childIndices.get(i);
        childNumbers[i] = fields[index].getNumber();
        Node childNode = fieldChildren[index];
        if (childNode == null) {
          throw new IllegalStateException("Missing child node for field " + childNumbers[i]);
        }
        children[i] = childNode;
        childWireTypes[i] =
            fields[index].getType() == FieldDescriptor.Type.GROUP
                ? WireFormat.WIRETYPE_START_GROUP
                : WireFormat.WIRETYPE_LENGTH_DELIMITED;
      }
    }

    /** Returns {@link #SKIP}, {@link #COPY} or {@link #RECURSE} for a field number. */
    int action(int fieldNumber) {
      if (fieldNumber < 64) {
        return (int) ((copyBits >>> fieldNumber) & 1)
            | (int) ((recurseBits >>> fieldNumber) & 1) << 1;
      }
      int i = Arrays.binarySearch(highNumbers, fieldNumber);
      return i < 0 ? SKIP : highActions[i];
    }

    /**
     * Returns the index in {@link #children} of a field with action {@link #RECURSE} in O(log M)
     * time via binary search over sorted {@link #childNumbers}.
     */
    int childIndex(int fieldNumber) {
      return Arrays.binarySearch(childNumbers, fieldNumber);
    }
  }

  /**
   * Copies the selected fields of a serialized message in a byte array to a compact buffer. Single
   * use.
   */
  private static final class ArrayFilter {
    private final byte[] in;
    private int pos;
    private int limit;
    byte[] out;
    int outPos;

    ArrayFilter(byte[] in, int pos, int limit) {
      this.in = in;
      this.pos = pos;
      this.limit = limit;
      this.out = new byte[Math.min(limit - pos, INITIAL_BUFFER_SIZE)];
    }

    /**
     * Copies the selected fields of the message that ends at {@code limit}, or at the end-group tag
     * {@code endGroupTag} if it is not 0.
     */
    void filterMessage(Node node, int endGroupTag, int depth)
        throws InvalidProtocolBufferException {
      if (depth > RECURSION_LIMIT) {
        throw recursionLimitExceeded();
      }
      int runStart = -1; // Start of a run of consecutive fields to copy, if any.
      while (true) {
        int tagStart = pos;
        if (pos == limit) {
          if (endGroupTag != 0) {
            throw truncated();
          }
          break;
        }
        int tag = readRawVarint32();
        int fieldNumber = WireFormat.getTagFieldNumber(tag);
        if (fieldNumber == 0) {
          throw new InvalidProtocolBufferException("Protocol message contained an invalid tag.");
        }
        if (tag == endGroupTag) {
          copy(runStart, tagStart);
          return;
        }
        int action = node.action(fieldNumber);
        int child = action == Node.RECURSE ? node.childIndex(fieldNumber) : -1;
        int wireType = WireFormat.getTagWireType(tag);
        if (child < 0 || wireType != node.childWireTypes[child]) {
          // Copy or skip the whole field. A regular parser stores a field with an unexpected wire
          // type as an unknown field, so such fields are copied unchanged.
          if (action == Node.SKIP) {
            copy(runStart, tagStart);
            runStart = -1;
          } else if (runStart < 0) {
            runStart = tagStart;
          }
          skipField(tag, depth);
          continue;
        }
        copy(runStart, tagStart);
        runStart = -1;
        copy(tagStart, pos);
        if (wireType == WireFormat.WIRETYPE_START_GROUP) {
          int childEndGroupTag = endGroupTag(fieldNumber);
          filterMessage(node.children[child], childEndGroupTag, depth + 1);
          writeVarint32(childEndGroupTag);
        } else {
          int length = readLength();
          int lengthSize = CodedOutputStream.computeUInt32SizeNoTag(length);
          // The filtered length is at most the original length, so its canonical varint encoding
          // fits in lengthSize bytes. Reserving the canonical size avoids spurious shifts when the
          // input uses overlong varint length prefixes.
          ensureCapacity(lengthSize);
          int lengthOffset = outPos;
          outPos += lengthSize;
          int oldLimit = limit;
          limit = pos + length;
          filterMessage(node.children[child], 0, depth + 1);
          limit = oldLimit;
          finishLength(lengthOffset, lengthSize);
        }
      }
      copy(runStart, pos);
    }

    /** Copies {@code in[start, end)} to the output if {@code start} is not negative. */
    private void copy(int start, int end) {
      if (start >= 0) {
        ensureCapacity(end - start);
        System.arraycopy(in, start, out, outPos, end - start);
        outPos += end - start;
      }
    }

    private void ensureCapacity(int extra) {
      if (extra > out.length - outPos) {
        out = Arrays.copyOf(out, Math.max(out.length * 2, outPos + extra));
      }
    }

    private void writeVarint32(int value) {
      ensureCapacity(5);
      outPos = putVarint32(out, outPos, value);
    }

    /**
     * Writes the length of the output after the {@code reserved} bytes at {@code offset} into them,
     * removing any reserved bytes that the length does not need. Because nesting depth is bounded
     * by {@link #RECURSION_LIMIT}, each output byte is shifted at most {@code RECURSION_LIMIT}
     * times.
     */
    private void finishLength(int offset, int reserved) {
      int start = offset + reserved;
      int length = outPos - start;
      int size = CodedOutputStream.computeUInt32SizeNoTag(length);
      if (size < reserved) {
        System.arraycopy(out, start, out, offset + size, length);
        outPos -= reserved - size;
      }
      putVarint32(out, offset, length);
    }

    @CanIgnoreReturnValue
    private static int putVarint32(byte[] buf, int pos, int value) {
      while ((value & ~0x7F) != 0) {
        buf[pos++] = (byte) ((value & 0x7F) | 0x80);
        value >>>= 7;
      }
      buf[pos++] = (byte) value;
      return pos;
    }

    // Switch expressions were released in Java 14, and protobuf supports Java 8.
    @SuppressWarnings("StatementSwitchToExpressionSwitch")
    private void skipField(int tag, int depth) throws InvalidProtocolBufferException {
      switch (WireFormat.getTagWireType(tag)) {
        case WireFormat.WIRETYPE_VARINT:
          skipRawVarint();
          return;
        case WireFormat.WIRETYPE_FIXED64:
          skipRawBytes(8);
          return;
        case WireFormat.WIRETYPE_LENGTH_DELIMITED:
          skipRawBytes(readLength());
          return;
        case WireFormat.WIRETYPE_START_GROUP:
          skipGroup(WireFormat.getTagFieldNumber(tag), depth + 1);
          return;
        case WireFormat.WIRETYPE_END_GROUP:
          throw new InvalidProtocolBufferException(
              "Protocol message end-group tag did not match expected tag.");
        case WireFormat.WIRETYPE_FIXED32:
          skipRawBytes(4);
          return;
        default:
          throw new InvalidProtocolBufferException.InvalidWireTypeException(
              "Protocol message tag had invalid wire type.");
      }
    }

    private void skipGroup(int fieldNumber, int depth) throws InvalidProtocolBufferException {
      if (depth > RECURSION_LIMIT) {
        throw recursionLimitExceeded();
      }
      int endGroupTag = endGroupTag(fieldNumber);
      while (true) {
        if (pos == limit) {
          throw truncated();
        }
        int tag = readRawVarint32();
        if (WireFormat.getTagFieldNumber(tag) == 0) {
          throw new InvalidProtocolBufferException("Protocol message contained an invalid tag.");
        }
        if (tag == endGroupTag) {
          return;
        }
        skipField(tag, depth);
      }
    }

    private int readLength() throws InvalidProtocolBufferException {
      int length = readRawVarint32();
      if (length < 0) {
        throw new InvalidProtocolBufferException(
            "CodedInputStream encountered an embedded string or message which claimed to have"
                + " negative size.");
      }
      if (length > limit - pos) {
        throw truncated();
      }
      return length;
    }

    private void skipRawBytes(int count) throws InvalidProtocolBufferException {
      if (count > limit - pos) {
        throw truncated();
      }
      pos += count;
    }

    /** Reads a varint, keeping the low 32 bits like {@link CodedInputStream#readRawVarint32()}. */
    private int readRawVarint32() throws InvalidProtocolBufferException {
      int p = pos;
      int result = 0;
      for (int shift = 0; shift < 32; shift += 7) {
        if (p == limit) {
          throw truncated();
        }
        byte b = in[p++];
        result |= (b & 0x7F) << shift;
        if (b >= 0) {
          pos = p;
          return result;
        }
      }
      // Discard the upper bits of a 64-bit varint.
      for (int i = 0; i < 5; i++) {
        if (p == limit) {
          throw truncated();
        }
        if (in[p++] >= 0) {
          pos = p;
          return result;
        }
      }
      throw malformedVarint();
    }

    private void skipRawVarint() throws InvalidProtocolBufferException {
      for (int i = 0; i < 10; i++) {
        if (pos == limit) {
          throw truncated();
        }
        if (in[pos++] >= 0) {
          return;
        }
      }
      throw malformedVarint();
    }

    private static int endGroupTag(int fieldNumber) {
      return (fieldNumber << 3) | WireFormat.WIRETYPE_END_GROUP;
    }

    private static InvalidProtocolBufferException truncated() {
      return new InvalidProtocolBufferException(
          "While parsing a protocol message, the input ended unexpectedly in the middle of a field."
              + "  This could mean either that the input has been truncated or that an embedded"
              + " message misreported its own length.");
    }

    private static InvalidProtocolBufferException malformedVarint() {
      return new InvalidProtocolBufferException("CodedInputStream encountered a malformed varint.");
    }

    private static InvalidProtocolBufferException recursionLimitExceeded() {
      return new InvalidProtocolBufferException(
          "Protocol message had too many levels of nesting.  May be malicious.");
    }
  }
}
