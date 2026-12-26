// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#include "google/protobuf/compiler/java/doc_comment.h"

#include <stddef.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/compiler/java/options.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/descriptor.pb.h"
#include "google/protobuf/io/printer.h"

namespace google {
namespace protobuf {
namespace compiler {
namespace java {

std::string EscapeJavadoc(absl::string_view input) {
  std::string result;
  result.reserve(input.size() * 2);

  char prev = '*';

  for (std::string::size_type i = 0; i < input.size(); i++) {
    char c = input[i];
    switch (c) {
      case '*':
        // Avoid "/*".
        if (prev == '/') {
          result.append("&#42;");
        } else {
          result.push_back(c);
        }
        break;
      case '/':
        // Avoid "*/".
        if (prev == '*') {
          result.append("&#47;");
        } else {
          result.push_back(c);
        }
        break;
      case '@':
        // '@' starts javadoc tags including the @deprecated tag, which will
        // cause a compile-time error if inserted before a declaration that
        // does not have a corresponding @Deprecated annotation.
        result.append("&#64;");
        break;
      case '<':
        // Avoid interpretation as HTML.
        result.append("&lt;");
        break;
      case '>':
        // Avoid interpretation as HTML.
        result.append("&gt;");
        break;
      case '&':
        // Avoid interpretation as HTML.
        result.append("&amp;");
        break;
      case '\\':
        // Java interprets Unicode escape sequences anywhere!
        result.append("&#92;");
        break;
      default:
        result.push_back(c);
        break;
    }

    prev = c;
  }

  return result;
}

static std::string EscapeKdoc(absl::string_view input) {
  std::string result;
  result.reserve(input.size() * 2);

  char prev = 'a';

  for (char c : input) {
    switch (c) {
      case '*':
        // Avoid "/*".
        if (prev == '/') {
          result.append("&#42;");
        } else {
          result.push_back(c);
        }
        break;
      case '/':
        // Avoid "*/".
        if (prev == '*') {
          result.append("&#47;");
        } else {
          result.push_back(c);
        }
        break;
      default:
        result.push_back(c);
        break;
    }

    prev = c;
  }

  return result;
}

static std::string KdocCodeFence(absl::string_view input) {
  size_t max_run = 0;
  size_t current_run = 0;
  for (char c : input) {
    if (c == '`') {
      current_run++;
      max_run = std::max(max_run, current_run);
    } else {
      current_run = 0;
    }
  }
  return std::string(std::max<size_t>(3, max_run + 1), '`');
}

static void WriteDocCommentBodyForLocation(io::Printer* printer,
                                           const SourceLocation& location,
                                           const Options options,
                                           const bool kdoc) {
  if (options.strip_nonfunctional_codegen) {
    // TODO: Remove once prototiller can avoid making
    // extraneous formatting changes to comments.
    return;
  }

  std::string comments = location.leading_comments.empty()
                             ? location.trailing_comments
                             : location.leading_comments;
  if (!comments.empty()) {
    if (kdoc) {
      comments = EscapeKdoc(comments);
    } else {
      comments = EscapeJavadoc(comments);
    }

    std::vector<std::string> lines = absl::StrSplit(comments, '\n');
    while (!lines.empty() && lines.back().empty()) {
      lines.pop_back();
    }

    // Find the longest common leading whitespace prefix across non-blank lines
    // so relative indentation inside <pre> / KDoc fences is preserved without
    // corrupting mixed tabs and spaces.
    bool has_non_blank = false;
    absl::string_view common_indent;
    for (const std::string& line : lines) {
      size_t first_non_space = line.find_first_not_of(" \t\r");
      if (first_non_space == std::string::npos) {
        continue;
      }
      absl::string_view indent =
          absl::string_view(line).substr(0, first_non_space);
      if (!has_non_blank) {
        common_indent = indent;
        has_non_blank = true;
      } else {
        size_t shared = 0;
        while (shared < common_indent.size() && shared < indent.size() &&
               common_indent[shared] == indent[shared]) {
          ++shared;
        }
        common_indent = common_indent.substr(0, shared);
      }
    }

    std::string fence = kdoc ? KdocCodeFence(comments) : "";
    if (kdoc) {
      printer->Print(" * $fence$\n", "fence", fence);
    } else {
      printer->Print(" * <pre>\n");
    }

    for (size_t i = 0; i < lines.size(); i++) {
      // Strip only the common leading indentation, keeping a single space
      // after `*` so lines starting with `/` cannot close the comment.
      std::string line = lines[i];
      if (line.find_first_not_of(" \t\r") == std::string::npos) {
        printer->Print(" *\n");
      } else {
        line.erase(0, common_indent.size());
        printer->Print(" * $line$\n", "line", line);
      }
    }

    if (kdoc) {
      printer->Print(" * $fence$\n", "fence", fence);
    } else {
      printer->Print(" * </pre>\n");
    }
    printer->Print(" *\n");
  }
}

template <typename DescriptorType>
static void WriteDocCommentBody(io::Printer* printer,
                                const DescriptorType* descriptor,
                                const Options options, const bool kdoc) {
  SourceLocation location;
  if (descriptor->GetSourceLocation(&location)) {
    WriteDocCommentBodyForLocation(printer, location, options, kdoc);
  }
}

static std::string FirstLineOf(const std::string& value) {
  std::string result = value;

  std::string::size_type pos = result.find_first_of('\n');
  if (pos != std::string::npos) {
    result.erase(pos);
  }

  // If line ends in an opening brace, make it "{ ... }" so it looks nice.
  if (!result.empty() && result[result.size() - 1] == '{') {
    result.append(" ... }");
  }

  return result;
}

static void WriteDebugString(io::Printer* printer, const FieldDescriptor* field,
                             const Options options, const bool kdoc) {
  std::string field_comment = FirstLineOf(field->DebugString());
  if (options.strip_nonfunctional_codegen) {
    field_comment = std::string(field->name());
  }
  if (kdoc) {
    printer->Print(" * `$def$`\n", "def", EscapeKdoc(field_comment));
  } else {
    printer->Print(" * <code>$def$</code>\n", "def",
                   EscapeJavadoc(field_comment));
  }
}

void WriteMessageDocComment(io::Printer* printer, const Descriptor* message,
                            const Options options, const bool kdoc) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, message, options, kdoc);
  if (kdoc) {
    printer->Print(
        " * Protobuf type `$fullname$`\n"
        " */\n",
        "fullname", EscapeKdoc(message->full_name()));
  } else {
    printer->Print(
        " * Protobuf type {@code $fullname$}\n"
        " */\n",
        "fullname", EscapeJavadoc(message->full_name()));
  }
}

void WriteFieldDocComment(io::Printer* printer, const FieldDescriptor* field,
                          const Options options, const bool kdoc) {
  // We start the comment with the main body based on the comments from the
  // .proto file (if present). We then continue with the field declaration,
  // e.g.:
  //   optional string foo = 5;
  // And then we end with the javadoc tags if applicable.
  // If the field is a group, the debug string might end with {.
  printer->Print("/**\n");
  WriteDocCommentBody(printer, field, options, kdoc);
  WriteDebugString(printer, field, options, kdoc);
  printer->Print(" */\n");
}

void WriteDeprecatedJavadoc(io::Printer* printer, const FieldDescriptor* field,
                            const FieldAccessorType type,
                            const Options options) {
  if (!field->options().deprecated()) {
    return;
  }

  std::string startLine = "0";
  SourceLocation location;
  if (field->GetSourceLocation(&location)) {
    // SourceLocation::start_line is 0-based; Code Search `;l=` is 1-based.
    startLine = absl::StrCat(static_cast<int64_t>(location.start_line) + 1);
  }

  printer->Print(" * @deprecated $name$ is deprecated.\n", "name",
                 field->full_name());
  if (!options.strip_nonfunctional_codegen) {
    printer->Print(" *     See $file$;l=$line$\n", "file",
                   field->file()->name(), "line", startLine);
  }
}

namespace {

// Streams Javadoc block tags directly to an io::Printer, lazily emitting the
// blank `*` separator line before the first tag (if any).
class BlockTagWriter {
 public:
  explicit BlockTagWriter(io::Printer* printer) : printer_(printer) {}

  template <typename... Args>
  void Print(const char* text, const Args&... args) {
    EmitSeparatorIfNeeded();
    printer_->Print(text, args...);
  }

  void WriteDeprecated(const FieldDescriptor* field,
                       const FieldAccessorType type, const Options options,
                       bool kdoc, bool is_private) {
    if (kdoc || is_private || !field->options().deprecated()) {
      return;
    }
    EmitSeparatorIfNeeded();
    WriteDeprecatedJavadoc(printer_, field, type, options);
  }

 private:
  void EmitSeparatorIfNeeded() {
    if (!emitted_separator_) {
      printer_->Print(" *\n");
      emitted_separator_ = true;
    }
  }

  io::Printer* printer_;
  bool emitted_separator_ = false;
};

}  // namespace

void WriteFieldAccessorDocComment(io::Printer* printer,
                                  const FieldDescriptor* field,
                                  const FieldAccessorType type,
                                  const Options options, const bool builder,
                                  const bool kdoc, const bool is_private) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, field, options, kdoc);
  WriteDebugString(printer, field, options, kdoc);
  BlockTagWriter tags(printer);
  bool throws_on_unrecognized = false;
  const bool is_open_enum =
      field->enum_type() != nullptr && !field->enum_type()->is_closed();
  switch (type) {
    case HAZZER:
      tags.Print(" * @return Whether the $name$ field is set.\n", "name",
                 field->camelcase_name());
      break;
    case GETTER:
      tags.Print(" * @return The $name$.\n", "name", field->camelcase_name());
      break;
    case SETTER:
      tags.Print(" * @param value The $name$ to set.\n", "name",
                 field->camelcase_name());
      throws_on_unrecognized = is_open_enum;
      break;
    case CLEARER:
      // Print nothing
      break;
    // Repeated
    case LIST_COUNT:
      tags.Print(" * @return The count of $name$.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_GETTER:
      tags.Print(" * @return A list containing the $name$.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_INDEXED_GETTER:
      tags.Print(" * @param index The index of the element to return.\n");
      tags.Print(" * @return The $name$ at the given index.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_INDEXED_SETTER:
      tags.Print(" * @param index The index to set the value at.\n");
      tags.Print(" * @param value The $name$ to set.\n", "name",
                 field->camelcase_name());
      throws_on_unrecognized = is_open_enum;
      break;
    case LIST_ADDER:
      tags.Print(" * @param value The $name$ to add.\n", "name",
                 field->camelcase_name());
      throws_on_unrecognized = is_open_enum;
      break;
    case LIST_MULTI_ADDER:
      tags.Print(" * @param values The $name$ to add.\n", "name",
                 field->camelcase_name());
      throws_on_unrecognized = is_open_enum;
      break;
  }
  if (builder) {
    tags.Print(" * @return This builder for chaining.\n");
  }
  if (throws_on_unrecognized) {
    tags.Print(
        " * @throws IllegalArgumentException if UNRECOGNIZED is provided.\n");
  }
  tags.WriteDeprecated(field, type, options, kdoc, is_private);
  printer->Print(" */\n");
}

void WriteFieldEnumValueAccessorDocComment(io::Printer* printer,
                                           const FieldDescriptor* field,
                                           const FieldAccessorType type,
                                           const Options options,
                                           const bool builder,
                                           const bool is_private) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, field, options, /* kdoc = */ false);
  WriteDebugString(printer, field, options, /* kdoc = */ false);
  BlockTagWriter tags(printer);
  switch (type) {
    case HAZZER:
      // Should never happen
      break;
    case GETTER:
      tags.Print(" * @return The enum numeric value on the wire for $name$.\n",
                 "name", field->camelcase_name());
      break;
    case SETTER:
      tags.Print(
          " * @param value The enum numeric value on the wire for $name$ to "
          "set.\n",
          "name", field->camelcase_name());
      break;
    case CLEARER:
      // Print nothing
      break;
    // Repeated
    case LIST_COUNT:
      // Should never happen
      break;
    case LIST_GETTER:
      tags.Print(
          " * @return A list containing the enum numeric values on the wire "
          "for $name$.\n",
          "name", field->camelcase_name());
      break;
    case LIST_INDEXED_GETTER:
      tags.Print(" * @param index The index of the value to return.\n");
      tags.Print(
          " * @return The enum numeric value on the wire of $name$ at the "
          "given index.\n",
          "name", field->camelcase_name());
      break;
    case LIST_INDEXED_SETTER:
      tags.Print(" * @param index The index to set the value at.\n");
      tags.Print(
          " * @param value The enum numeric value on the wire for $name$ to "
          "set.\n",
          "name", field->camelcase_name());
      break;
    case LIST_ADDER:
      tags.Print(
          " * @param value The enum numeric value on the wire for $name$ to "
          "add.\n",
          "name", field->camelcase_name());
      break;
    case LIST_MULTI_ADDER:
      tags.Print(
          " * @param values The enum numeric values on the wire for $name$ to "
          "add.\n",
          "name", field->camelcase_name());
      break;
  }
  if (builder) {
    tags.Print(" * @return This builder for chaining.\n");
  }
  tags.WriteDeprecated(field, type, options, /* kdoc = */ false, is_private);
  printer->Print(" */\n");
}

void WriteFieldStringBytesAccessorDocComment(
    io::Printer* printer, const FieldDescriptor* field,
    const FieldAccessorType type, const Options options, const bool builder,
    const bool kdoc, const bool is_private) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, field, options, kdoc);
  WriteDebugString(printer, field, options, kdoc);
  BlockTagWriter tags(printer);
  switch (type) {
    case HAZZER:
      // Should never happen
      break;
    case GETTER:
      tags.Print(" * @return The bytes for $name$.\n", "name",
                 field->camelcase_name());
      break;
    case SETTER:
      tags.Print(" * @param value The bytes for $name$ to set.\n", "name",
                 field->camelcase_name());
      break;
    case CLEARER:
      // Print nothing
      break;
    // Repeated
    case LIST_COUNT:
      // Should never happen
      break;
    case LIST_GETTER:
      tags.Print(" * @return A list containing the bytes for $name$.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_INDEXED_GETTER:
      tags.Print(" * @param index The index of the value to return.\n");
      tags.Print(" * @return The bytes for $name$ at the given index.\n",
                 "name", field->camelcase_name());
      break;
    case LIST_INDEXED_SETTER:
      tags.Print(" * @param index The index to set the value at.\n");
      tags.Print(" * @param value The bytes for $name$ to set.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_ADDER:
      tags.Print(" * @param value The bytes for $name$ to add.\n", "name",
                 field->camelcase_name());
      break;
    case LIST_MULTI_ADDER:
      tags.Print(" * @param values The bytes for $name$ to add.\n", "name",
                 field->camelcase_name());
      break;
  }
  if (builder) {
    tags.Print(" * @return This builder for chaining.\n");
  }
  tags.WriteDeprecated(field, type, options, kdoc, is_private);
  printer->Print(" */\n");
}

// Enum

void WriteEnumDocComment(io::Printer* printer, const EnumDescriptor* enum_,
                         const Options options, const bool kdoc) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, enum_, options, kdoc);
  if (kdoc) {
    printer->Print(
        " * Protobuf enum `$fullname$`\n"
        " */\n",
        "fullname", EscapeKdoc(enum_->full_name()));
  } else {
    printer->Print(
        " * Protobuf enum {@code $fullname$}\n"
        " */\n",
        "fullname", EscapeJavadoc(enum_->full_name()));
  }
}

void WriteEnumValueDocComment(io::Printer* printer,
                              const EnumValueDescriptor* value,
                              const Options options) {
  if (options.strip_nonfunctional_codegen) {
    return;
  }
  printer->Print("/**\n");
  WriteDocCommentBody(printer, value, options, /* kdoc */ false);
  printer->Print(
      " * <code>$def$</code>\n"
      " */\n",
      "def", EscapeJavadoc(FirstLineOf(value->DebugString())));
}

void WriteServiceDocComment(io::Printer* printer,
                            const ServiceDescriptor* service,
                            const Options options) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, service, options, /* kdoc */ false);
  printer->Print(
      " * Protobuf service {@code $fullname$}\n"
      " */\n",
      "fullname", EscapeJavadoc(service->full_name()));
}

void WriteMethodDocComment(io::Printer* printer, const MethodDescriptor* method,
                           const Options options) {
  printer->Print("/**\n");
  WriteDocCommentBody(printer, method, options, /* kdoc */ false);
  printer->Print(
      " * <code>$def$</code>\n"
      " */\n",
      "def", EscapeJavadoc(FirstLineOf(method->DebugString())));
}

}  // namespace java
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
