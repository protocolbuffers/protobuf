// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "names.h"

#include <Zend/zend_smart_str.h>
#include <string.h>

#include "protobuf.h"

/* def name -> classname ******************************************************/

// BEGIN RESERVED NAMES
// @see php/update_reserved_words.sh - DO NOT MODIFY THIS LIST MANUALLY
const char* const kReservedNames[] = {
    "abstract",   "and",        "array",        "as",
    "bool",       "break",      "callable",     "case",
    "catch",      "class",      "clone",        "const",
    "continue",   "declare",    "default",      "die",
    "do",         "echo",       "else",         "elseif",
    "empty",      "enddeclare", "endfor",       "endforeach",
    "endif",      "endswitch",  "endwhile",     "eval",
    "exit",       "extends",    "false",        "final",
    "finally",    "float",      "fn",           "for",
    "foreach",    "function",   "global",       "goto",
    "if",         "implements", "include",      "include_once",
    "instanceof", "insteadof",  "int",          "interface",
    "isset",      "iterable",   "list",         "match",
    "mixed",      "namespace",  "never",        "new",
    "null",       "object",     "or",           "parent",
    "print",      "private",    "protected",    "public",
    "readonly",   "require",    "require_once", "return",
    "self",       "static",     "string",       "switch",
    "throw",      "trait",      "true",         "try",
    "unset",      "use",        "var",          "void",
    "while",      "xor",        "yield",        NULL};
// END RESERVED NAMES

const char* const kPreviouslyUnreservedNames[] = {"readonly", NULL};

static char nolocale_tolower(char ch) {
  if (ch >= 'A' && ch <= 'Z') {
    return ch - ('A' - 'a');
  } else {
    return ch;
  }
}

static char nolocale_toupper(char ch) {
  if (ch >= 'a' && ch <= 'z') {
    return ch - ('a' - 'A');
  } else {
    return ch;
  }
}

static bool equals_nolocale_lower(const char* str, size_t length,
                                  const char* lower) {
  for (size_t i = 0; i < length; ++i) {
    if (lower[i] == '\0' || nolocale_tolower(str[i]) != lower[i]) {
      return false;
    }
  }
  return lower[length] == '\0';
}

static bool is_reserved_name(const char* name, size_t length) {
  for (int i = 0; kReservedNames[i]; i++) {
    if (equals_nolocale_lower(name, length, kReservedNames[i])) {
      return true;
    }
  }
  return false;
}

static bool is_previously_unreserved_name(const char* name, size_t length) {
  for (int i = 0; kPreviouslyUnreservedNames[i]; i++) {
    if (equals_nolocale_lower(name, length, kPreviouslyUnreservedNames[i])) {
      return true;
    }
  }
  return false;
}

static bool is_reserved(const char* segment, size_t length, bool previous) {
  bool result = is_reserved_name(segment, length);
  if (result && previous && is_previously_unreserved_name(segment, length)) {
    result = false;
  }
  return result;
}

static size_t str_view_cstr_len(upb_StringView str) {
  if (str.size == 0) {
    return 0;
  }
  const char* nul = memchr(str.data, '\0', str.size);
  return nul ? (size_t)(nul - str.data) : str.size;
}

static void fill_prefix(const char* segment, size_t length,
                        const char* prefix_given, size_t prefix_len,
                        const char* package_name, smart_str* classname,
                        bool previous) {
  if (prefix_len != 0) {
    smart_str_appendl(classname, prefix_given, prefix_len);
  } else {
    if (is_reserved(segment, length, previous)) {
      if (package_name != NULL &&
          strcmp("google.protobuf", package_name) == 0) {
        smart_str_appendl(classname, "GPB", 3);
      } else {
        smart_str_appendl(classname, "PB", 2);
      }
    }
  }
}

static void fill_segment(const char* segment, size_t length,
                         smart_str* classname, bool use_camel) {
  if (length == 0) {
    return;
  }
  if (use_camel && (segment[0] < 'A' || segment[0] > 'Z')) {
    smart_str_appendc(classname, nolocale_toupper(segment[0]));
    if (length > 1) {
      smart_str_appendl(classname, segment + 1, length - 1);
    }
  } else {
    smart_str_appendl(classname, segment, length);
  }
}

static void fill_namespace(const char* package, bool has_php_namespace,
                           upb_StringView php_namespace, smart_str* classname,
                           bool previous) {
  if (has_php_namespace) {
    size_t php_namespace_len = str_view_cstr_len(php_namespace);
    if (php_namespace_len != 0) {
      smart_str_appendl(classname, php_namespace.data, php_namespace_len);
      smart_str_appendc(classname, '\\');
    }
  } else if (package != NULL) {
    size_t i = 0;
    size_t package_len = strlen(package);
    while (i < package_len) {
      size_t j = i;
      while (j < package_len && package[j] != '.') {
        j++;
      }
      fill_prefix(package + i, j - i, NULL, 0, package, classname, previous);
      fill_segment(package + i, j - i, classname, true);
      smart_str_appendc(classname, '\\');
      i = j + 1;
    }
  }
}

static void fill_classname(const char* fullname, const char* package,
                           upb_StringView prefix, smart_str* classname,
                           bool previous) {
  size_t classname_start = 0;
  if (package != NULL) {
    size_t package_len = strlen(package);
    classname_start = package_len == 0 ? 0 : package_len + 1;
  }
  size_t fullname_len = strlen(fullname);
  size_t prefix_len = str_view_cstr_len(prefix);

  size_t i = classname_start;
  while (i < fullname_len) {
    size_t j = i;
    while (j < fullname_len && fullname[j] != '.') {
      j++;
    }
    fill_prefix(fullname + i, j - i, prefix.data, prefix_len, package,
                classname, previous);
    fill_segment(fullname + i, j - i, classname, false);
    if (j != fullname_len) {
      smart_str_appendc(classname, '\\');
    }
    i = j + 1;
  }
}

zend_string* GetPhpClassname(const upb_FileDef* file, const char* fullname,
                             bool previous) {
  const google_protobuf_FileOptions* opts = upb_FileDef_Options(file);
  const char* package = upb_FileDef_Package(file);
  bool has_php_namespace = google_protobuf_FileOptions_has_php_namespace(opts);
  upb_StringView php_namespace =
      has_php_namespace ? google_protobuf_FileOptions_php_namespace(opts)
                        : upb_StringView_FromDataAndSize(NULL, 0);
  bool has_prefix = google_protobuf_FileOptions_has_php_class_prefix(opts);
  upb_StringView prefix =
      has_prefix ? google_protobuf_FileOptions_php_class_prefix(opts)
                 : upb_StringView_FromDataAndSize(NULL, 0);

  smart_str namesink = {0};

  fill_namespace(package, has_php_namespace, php_namespace, &namesink,
                 previous);
  fill_classname(fullname, package, prefix, &namesink, previous);
  return smart_str_extract(&namesink);
}

bool IsPreviouslyUnreservedClassName(const char* fullname) {
  const char* classname = strrchr(fullname, '\\');
  if (classname) {
    classname += 1;
  } else {
    classname = fullname;
  }
  if (strncmp(classname, "PB", 2) != 0) {
    return false;
  }
  classname += 2;
  return is_previously_unreserved_name(classname, strlen(classname));
}
