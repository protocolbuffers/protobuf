// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/objectivec/generator.h"

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_set.h"
#include "absl/memory/memory.h"
#include "absl/strings/ascii.h"
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "absl/strings/strip.h"
#include "google/protobuf/compiler/code_generator.h"
#include "google/protobuf/compiler/objectivec/file.h"
#include "google/protobuf/compiler/objectivec/names.h"
#include "google/protobuf/compiler/objectivec/options.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/io/printer.h"
#include "google/protobuf/io/zero_copy_stream.h"

namespace google {
namespace protobuf {
namespace compiler {
namespace objectivec {

namespace {

// Convert a string with "yes"/"no" (case insensitive) to a boolean, returning
// true/false for if the input string was a valid value. The empty string is
// also treated as a true value. If the input string is invalid, `result` is
// unchanged.
bool StringToBool(const std::string& value, bool* result) {
  std::string upper_value(value);
  absl::AsciiStrToUpper(&upper_value);
  if (upper_value == "NO") {
    *result = false;
    return true;
  }
  if (upper_value == "YES" || upper_value.empty()) {
    *result = true;
    return true;
  }

  return false;
}

std::string NumberedObjCMFileName(absl::string_view basename, int number) {
  return absl::StrCat(basename, ".out/", number, ".pbobjc.m");
}

}  // namespace

bool ObjectiveCGenerator::Generate(const FileDescriptor* file,
                                   const std::string& parameter,
                                   GeneratorContext* context,
                                   std::string* error) const {
  *error = "Unimplemented Generate() method. Call GenerateAll() instead.";
  return false;
}

bool ObjectiveCGenerator::GenerateAll(
    const std::vector<const FileDescriptor*>& files,
    const std::string& parameter, GeneratorContext* context,
    std::string* error) const {
  // -----------------------------------------------------------------
  // Parse generator options. These options are passed to the compiler using the
  // --objc_opt flag. The options are passed as a comma separated list of
  // options along with their values. If the option appears multiple times, only
  // the last value will be considered.
  //
  // e.g. protoc ...
  // --objc_opt=expected_prefixes=file.txt,generate_for_named_framework=MyFramework

  Options validation_options;
  GenerationOptions generation_options;

  // Set default value for extension generation mode to class based.
   generation_options.extension_generation_mode =
     ExtensionGenerationMode::kClassBased;

  std::vector<std::pair<std::string, std::string> > options;
  ParseGeneratorParameter(parameter, &options);
  for (size_t i = 0; i < options.size(); i++) {
    if (options[i].first == "expected_prefixes_path") {
      // Path to find a file containing the expected prefixes
      // (objc_class_prefix "PREFIX") for proto packages (package NAME). The
      // generator will then issue warnings/errors if in the proto files being
      // generated the option is not listed/wrong/etc in the file.
      //
      // The format of the file is:
      //   - An entry is a line of "package=prefix".
      //   - Comments start with "#".
      //   - A comment can go on a line after a expected package/prefix pair.
      //     (i.e. - "package=prefix # comment")
      //   - For files that do NOT have a proto package (not recommended), an
      //     entry can be made as "no_package:PATH=prefix", where PATH is the
      //     path for the .proto file.
      //
      // There is no validation that the prefixes are good prefixes, it is
      // assumed that they are when you create the file.
      validation_options.expected_prefixes_path = options[i].second;
    } else if (options[i].first == "expected_prefixes_suppressions") {
      // A semicolon delimited string that lists the paths of .proto files to
      // exclude from the package prefix validations (expected_prefixes_path).
      // This is provided as an "out", to skip some files being checked.
      for (absl::string_view split_piece :
           absl::StrSplit(options[i].second, ';', absl::SkipEmpty())) {
        validation_options.expected_prefixes_suppressions.push_back(
            std::string(split_piece));
      }
    } else if (options[i].first == "prefixes_must_be_registered") {
      // If objc prefix file option value must be registered to be used. This
      // option has no meaning if an "expected_prefixes_path" isn't set. The
      // available options are:
      //   "no": They don't have to be registered.
      //   "yes": They must be registered and an error will be raised if a files
      //     tried to use a prefix that isn't registered.
      // Default is "no".
      if (!StringToBool(options[i].second,
                        &validation_options.prefixes_must_be_registered)) {
        *error = absl::StrCat(
            "error: Unknown value for prefixes_must_be_registered: ",
            options[i].second);
        return false;
      }
    } else if (options[i].first == "require_prefixes") {
      // If every file must have an objc prefix file option to be used. The
      // available options are:
      //   "no": Files can be generated without the prefix option.
      //   "yes": Files must have the objc prefix option, and an error will be
      //     raised if a files doesn't have one.
      // Default is "no".
      if (!StringToBool(options[i].second,
                        &validation_options.require_prefixes)) {
        *error = absl::StrCat("error: Unknown value for require_prefixes: ",
                              options[i].second);
        return false;
      }
    } else if (options[i].first == "generate_for_named_framework") {
      // The name of the framework that protos are being generated for. This
      // will cause the #import statements to be framework based using this
      // name (i.e. - "#import <NAME/proto.pbobjc.h>).
      //
      // NOTE: If this option is used with
      // named_framework_to_proto_path_mappings_path, then this is effectively
      // the "default" framework name used for everything that wasn't mapped by
      // the mapping file.
      generation_options.generate_for_named_framework = options[i].second;
    } else if (options[i].first ==
               "named_framework_to_proto_path_mappings_path") {
      // Path to find a file containing the list of framework names and proto
      // files. The generator uses this to decide if a proto file
      // referenced should use a framework style import vs. a user level import
      // (#import <FRAMEWORK/file.pbobjc.h> vs #import "dir/file.pbobjc.h").
      //
      // The format of the file is:
      //   - An entry is a line of "frameworkName: file.proto, dir/file2.proto".
      //   - Comments start with "#".
      //   - A comment can go on a line after a expected package/prefix pair.
      //     (i.e. - "frameworkName: file.proto # comment")
      //
      // Any number of files can be listed for a framework, just separate them
      // with commas.
      //
      // There can be multiple lines listing the same frameworkName in case it
      // has a lot of proto files included in it; having multiple lines makes
      // things easier to read. If a proto file is not configured in the
      // mappings file, it will use the default framework name if one was passed
      // with generate_for_named_framework, or the relative path to its include
      // path otherwise.
      generation_options.named_framework_to_proto_path_mappings_path =
          options[i].second;
    } else if (options[i].first == "runtime_import_prefix") {
      // Path to use as a prefix on #imports of runtime provided headers in the
      // generated files. When integrating ObjC protos into a build system,
      // this can be used to avoid having to add the runtime directory to the
      // header search path since the generate #import will be more complete.
      generation_options.runtime_import_prefix =
          std::string(absl::StripSuffix(options[i].second, "/"));
    } else if (options[i].first == "package_to_prefix_mappings_path") {
      // Path to use for when loading the objc class prefix mappings to use.
      // The `objc_class_prefix` file option is always honored first if one is
      // present. This option also has precedent over the use_package_as_prefix
      // option.
      //
      // The format of the file is:
      //   - An entry is a line of "package=prefix".
      //   - Comments start with "#".
      //   - A comment can go on a line after a expected package/prefix pair.
      //     (i.e. - "package=prefix # comment")
      //   - For files that do NOT have a proto package (not recommended), an
      //     entry can be made as "no_package:PATH=prefix", where PATH is the
      //     path for the .proto file.
      //
      SetPackageToPrefixMappingsPath(options[i].second);
    } else if (options[i].first == "use_package_as_prefix") {
      // Controls how the symbols should be prefixed to avoid symbols
      // collisions. The objc_class_prefix file option is always honored, this
      // is just what to do if that isn't set. The available options are:
      //   "no": Not prefixed (the existing mode).
      //   "yes": Make a prefix out of the proto package.
      bool value = false;
      if (StringToBool(options[i].second, &value)) {
        SetUseProtoPackageAsDefaultPrefix(value);
      } else {
        *error = absl::StrCat("error: Unknown use_package_as_prefix: ",
                              options[i].second);
        return false;
      }
    } else if (options[i].first == "proto_package_prefix_exceptions_path") {
      // Path to find a file containing the list of proto package names that are
      // exceptions when use_package_as_prefix is enabled. This can be used to
      // migrate packages one at a time to use_package_as_prefix since there
      // are likely code updates needed with each one.
      //
      // The format of the file is:
      //   - An entry is a line of "proto.package.name".
      //   - Comments start with "#".
      //   - A comment can go on a line after a expected package/prefix pair.
      //     (i.e. - "some.proto.package # comment")
      SetProtoPackagePrefixExceptionList(options[i].second);
    } else if (options[i].first == "package_as_prefix_forced_prefix") {
      // String to use as the prefix when deriving a prefix from the package
      // name. So this only applies when use_package_as_prefix is also used.
      SetForcedPackagePrefix(options[i].second);
    } else if (options[i].first == "headers_use_forward_declarations") {
      if (!StringToBool(options[i].second,
                        &generation_options.headers_use_forward_declarations)) {
        *error = absl::StrCat(
            "error: Unknown value for headers_use_forward_declarations: ",
            options[i].second);
        return false;
      }
    } else if (options[i].first == "strip_custom_options") {
      // Controls if extensions that define custom options are included the
      // generated code. Since ObjC protos does not capture these descriptor
      // options, there normally isn't a need for these extensions. Docs on
      // custom options:
      //   https://protobuf.dev/programming-guides/proto2/#customoptions
      if (!StringToBool(options[i].second,
                        &generation_options.strip_custom_options)) {
        *error = absl::StrCat("error: Unknown value for strip_custom_options: ",
                              options[i].second);
        return false;
      }
    } else if (options[i].first == "generate_minimal_imports") {
      // Controls if minimal imports should be generated from a files imports.
      // Since custom options require imports, they current cause generated
      // imports even though there is nothing captured in the generated code,
      // this provides smaller imports only for the things referenced. This
      // could break code in complex cases where code uses types via long
      // import chains with public imports mixed through the way, as things
      // that aren't really needed for the local usages could be pruned.
      if (!StringToBool(options[i].second,
                        &generation_options.generate_minimal_imports)) {
        *error =
            absl::StrCat("error: Unknown value for generate_minimal_imports: ",
                         options[i].second);
        return false;
      }
    } else if (options[i].first == "experimental_multi_source_generation") {
      // This is an experimental option, and could be removed or change at any
      // time; it is not documented in the README.md for that reason.
      //
      // Enables a mode where the generated source is split across multiple .m
      // files; this is to explore impacts on code size when not
      // compiling/linking with `-ObjC` as then only linker visible needs should
      // be pulled into the builds. Multi-source generation requires
      // `extension_generation_mode=c_function`. The available options are:
      //   "all": Each ObjC message class, the file's extension registry
      //     function, and each extension descriptor function generates to a
      //     unique .m file.
      //   "extensions_only": The messages and enums of a file generate to one
      //     .m file (the same code as without multi source generation). The
      //     file's extension registry function and each extension descriptor
      //     function generate to their own .m files. This keeps the classes of
      //     a file together, so not linking with `-ObjC` (or `alwayslink`) only
      //     changes which extensions get linked.
      // Without this option, each .proto file generates a single .m file.
      if (options[i].second == "all") {
        generation_options.experimental_multi_source_generation =
            MultiSourceGenerationMode::kAll;
      } else if (options[i].second == "extensions_only") {
        generation_options.experimental_multi_source_generation =
            MultiSourceGenerationMode::kExtensionsOnly;
      } else {
        *error = absl::StrCat(
            "error: Unknown value for experimental_multi_source_generation. "
            "Expected one of 'all' or 'extensions_only'. Got: '",
            options[i].second, "'");
        return false;
      }
    } else if (options[i].first == "experimental_strip_nonfunctional_codegen") {
      if (!StringToBool(
              options[i].second,
              &generation_options.experimental_strip_nonfunctional_codegen)) {
        *error = absl::StrCat(
            "error: Unknown value for "
            "experimental_strip_nonfunctional_codegen: ",
            options[i].second);
        return false;
      }
    } else if (options[i].first == "experimental_global_extension_registry") {
      // This is an experimental option, and could be removed or change at any
      // time; it is not documented in the README.md for that reason.
      //
      // When enabled, each C function extension records its description in the
      // extension registration Mach-O section (see
      // GPBDescriptor_PackagePrivate.h), so the extension can be found by
      // +[GPBExtensionRegistry globalExtensionRegistry] if it is linked into
      // the process. Requires `extension_generation_mode=c_function`. Default
      // is "no", which generates the same code as before this option existed.
      if (!StringToBool(
              options[i].second,
              &generation_options.experimental_global_extension_registry)) {
        *error = absl::StrCat(
            "error: Unknown value for "
            "experimental_global_extension_registry: ",
            options[i].second);
        return false;
      }
    } else if (options[i].first ==
               "experimental_disable_file_extension_registry") {
      // This is an experimental option, and could be removed or change at any
      // time; it is not documented in the README.md for that reason.
      //
      // When enabled, the per-file GPBExtensionRegistry C function
      // (`<File>_Registry(void)`) is not generated. Requires
      // `extension_generation_mode=c_function`. Default is "no".
      if (!StringToBool(options[i].second,
                        &generation_options
                             .experimental_disable_file_extension_registry)) {
        *error = absl::StrCat(
            "error: Unknown value for "
            "experimental_disable_file_extension_registry: ",
            options[i].second);
        return false;
      }
    } else if (options[i].first == "annotation_pragma_name") {
      generation_options.annotation_pragma_name = options[i].second;
    } else if (options[i].first == "annotation_guard_name") {
      generation_options.annotation_guard_name = options[i].second;
    } else if (options[i].first == "extension_generation_mode") {
      // This option controls the generation mode for extension code. The
      // available options are:
      //   "c_function": Root classes are removed. Extension descriptor and
      //     registry functions are generated as C functions. This is the
      //     preferred mode for new code, because it avoids potential namespace
      //     collisions, allows the generated code to be stripped by the linker,
      //     reduces binary size, and defers some initialization logic to the
      //     first use instead of at app startup.
      //   "class_based": Root classes are kept. Extension descriptor and
      //     registry functions are generated as ObjC classes & methods.
      //   "migration": C function based descriptor and registry functions are
      //     generated alongside ObjC classes and methods. This is intended to
      //     be a transitional state to help with migration to C function mode.
      if (options[i].second == "c_function") {
        generation_options.extension_generation_mode =
            ExtensionGenerationMode::kCFunction;
      } else if (options[i].second == "class_based") {
        generation_options.extension_generation_mode =
            ExtensionGenerationMode::kClassBased;
      } else if (options[i].second == "migration") {
        generation_options.extension_generation_mode =
            ExtensionGenerationMode::kMigration;
      } else {
        *error = absl::StrCat(
            "error: Unknown value for extension_generation_mode. Expected one "
            "of 'c_function', 'class_based', or 'migration'. Got: ",
            options[i].second);
        return false;
      }
    } else {
      *error =
          absl::StrCat("error: Unknown generator option: ", options[i].first);
      return false;
    }
  }

  // Multi source generation requires C function extensions and forces off the
  // use of fwd decls in favor of imports.
  if (generation_options.IsMultiSourceGeneration()) {
    if (generation_options.extension_generation_mode !=
        ExtensionGenerationMode::kCFunction) {
      *error =
          "error: experimental_multi_source_generation requires "
          "extension_generation_mode=c_function.";
      return false;
    }
    generation_options.headers_use_forward_declarations = false;
  }
  if (generation_options.experimental_strip_nonfunctional_codegen) {
    generation_options.generate_minimal_imports = true;
  }
  if (generation_options.experimental_global_extension_registry) {
    if (generation_options.extension_generation_mode !=
        ExtensionGenerationMode::kCFunction) {
      *error =
          "error: experimental_global_extension_registry requires "
          "extension_generation_mode=c_function.";
      return false;
    }
  }
  if (generation_options.experimental_disable_file_extension_registry) {
    if (generation_options.extension_generation_mode !=
        ExtensionGenerationMode::kCFunction) {
      *error =
          "error: experimental_disable_file_extension_registry requires "
          "extension_generation_mode=c_function.";
      return false;
    }
  }

  // -----------------------------------------------------------------

  // NOTE: src/google/protobuf/compiler/plugin.cc makes use of cerr for some
  // error cases, so it seems to be ok to use as a back door for warnings.

  // This is a way to turn off these warnings, the intent is that if you find
  // this then you also did as asked and filed an issue so the need for the
  // generation option or language support is known. But it allows you to keep
  // your builds quiet after opening the issue. The value of the environment
  // variable should be a comma separated list of the names of the options to
  // suppress their usage warning (or "dropping_objc_support" to suppress the
  // deprecation of Objective-C support).
  char* options_warnings_suppressions_cstr =
      getenv("GPB_OBJC_SUPPRESS_DEPRECATED_OPTIONS_WARNINGS");
  const absl::string_view options_warnings_suppressions =
      options_warnings_suppressions_cstr != nullptr
          ? options_warnings_suppressions_cstr
          : "";
  if (!absl::StrContains(options_warnings_suppressions,
                         "dropping_objc_support")) {
    std::cerr
        << "warning: Objective-C support is deprecated and will be dropped "
           "in Q1 2027. If you have questions or concerns, please file an "
           "issue at https://github.com/protocolbuffers/protobuf/issues."
        << std::endl;
    std::cerr.flush();
  }
  if (generation_options.headers_use_forward_declarations &&
      !absl::StrContains(options_warnings_suppressions,
                         "headers_use_forward_declarations")) {
    std::cerr << "WARNING: headers_use_forward_declarations is enabled, this "
                 "is deprecated and will be removed in the future. If you have "
                 "a need for enabling it please file an issue at "
                 "https://github.com/protocolbuffers/protobuf/issues with "
                 "your use case."
              << std::endl;
    std::cerr.flush();
  }
  if (!generation_options.strip_custom_options &&
      !absl::StrContains(options_warnings_suppressions,
                         "strip_custom_options")) {
    std::cerr << "WARNING: strip_custom_options is disabled, this is "
                 "deprecated and will be removed in the future. If you have a "
                 "need for disabling it please file an issue at "
                 "https://github.com/protocolbuffers/protobuf/issues with "
                 "your use case."
              << std::endl;
    std::cerr.flush();
  }

  // -----------------------------------------------------------------

  // These are not official generation options and could be removed/changed in
  // the future and doing that won't count as a breaking change.
  bool headers_only = getenv("GPB_OBJC_HEADERS_ONLY") != nullptr;
  absl::flat_hash_set<std::string> skip_impls;
  if (getenv("GPB_OBJC_SKIP_IMPLS_FILE") != nullptr) {
    std::ifstream skip_file(getenv("GPB_OBJC_SKIP_IMPLS_FILE"));
    if (skip_file.is_open()) {
      std::string line;
      while (std::getline(skip_file, line)) {
        skip_impls.insert(line);
      }
    } else {
      *error = "error: Failed to open GPB_OBJC_SKIP_IMPLS_FILE file";
      return false;
    }
  }

  // -----------------------------------------------------------------

  if (generation_options.IsMultiSourceGeneration() && !headers_only) {
    for (const auto& file : files) {
      if (skip_impls.count(file->name()) == 0 &&
          IsProtobufLibraryBundledProtoFile(file)) {
        *error = absl::StrCat(
            "error: experimental_multi_source_generation is not supported for "
            "bundled proto file: ",
            file->name());
        return false;
      }
    }
  }

  if (generation_options.annotation_guard_name.empty() !=
      generation_options.annotation_pragma_name.empty()) {
    *error =
        "error: both annotation_guard_name and annotation_pragma_name must "
        "be set to output annotations";
    return false;
  }
  bool should_annotate_headers =
      !generation_options.annotation_pragma_name.empty() &&
      !generation_options.annotation_guard_name.empty();

  // -----------------------------------------------------------------

  // Validate the objc prefix/package pairings.
  if (!ValidateObjCClassPrefixes(files, validation_options, error)) {
    // *error will have been filled in.
    return false;
  }

  FileGenerator::CommonState state(!generation_options.strip_custom_options);
  for (const auto& file : files) {
    const FileGenerator file_generator(GetEdition(*file), file,
                                       generation_options, state);
    std::string filepath = FilePath(file);

    // Generate header.
    {
      auto output =
          absl::WrapUnique(context->Open(absl::StrCat(filepath, ".pbobjc.h")));
      GeneratedCodeInfo annotations;
      io::AnnotationProtoCollector<GeneratedCodeInfo> annotation_collector(
          &annotations);
      io::Printer::Options options;
      std::string info_path = "";
      if (should_annotate_headers) {
        info_path = absl::StrCat(filepath, ".pbobjc.h.meta");
        options.annotation_collector = &annotation_collector;
      }
      io::Printer printer(output.get(), options);
      file_generator.GenerateHeader(&printer, info_path);
      if (printer.failed()) {
        *error = absl::StrCat("error: internal error generating a header: ",
                              file->name());
        return false;
      }

      if (should_annotate_headers) {
        auto info_output = absl::WrapUnique(context->Open(info_path));
        if (!annotations.SerializeToZeroCopyStream(info_output.get())) {
          *error = absl::StrCat("error: internal error writing annotations: ",
                                info_path);
          return false;
        }
      }
    }

    // Generate m file(s).
    if (!headers_only && skip_impls.count(file->name()) == 0) {
      int file_number = 0;
      switch (generation_options.experimental_multi_source_generation) {
        case MultiSourceGenerationMode::kNone: {
          // Normal single-file generation: everything goes into one .pbobjc.m.
          auto output = absl::WrapUnique(
              context->Open(absl::StrCat(filepath, ".pbobjc.m")));
          io::Printer printer(output.get());
          file_generator.GenerateSource(&printer);
          if (printer.failed()) {
            *error = absl::StrCat(
                "error: internal error generating an implementation:",
                file->name());
            return false;
          }
          break;
        }

        case MultiSourceGenerationMode::kExtensionsOnly:
        case MultiSourceGenerationMode::kAll: {
          // Generate the file's extension registry function in its own file so
          // that referencing a message or enum of the file does not also pull
          // in the registry (and through it every extension of the file and of
          // its imports).
          if (!generation_options
                   .experimental_disable_file_extension_registry) {
            std::unique_ptr<io::ZeroCopyOutputStream> output(
                context->Open(NumberedObjCMFileName(filepath, file_number++)));
            io::Printer printer(output.get());
            file_generator.GenerateGlobalSource(&printer);
            if (printer.failed()) {
              *error = absl::StrCat(
                  "error: internal error generating an implementation:",
                  file->name());
              return false;
            }
          }

          if (generation_options.experimental_multi_source_generation ==
              MultiSourceGenerationMode::kExtensionsOnly) {
            // The messages and enums (and the FileDescriptor) stay together in
            // one file, the same as without multi source generation.
            if (file_generator.NumEnums() > 0 ||
                file_generator.NumMessages() > 0) {
              std::unique_ptr<io::ZeroCopyOutputStream> output(context->Open(
                  NumberedObjCMFileName(filepath, file_number++)));
              io::Printer printer(output.get());
              file_generator.GenerateSourceForMessagesAndEnums(&printer);
              if (printer.failed()) {
                *error = absl::StrCat(
                    "error: internal error generating a message/enum "
                    "implementation(s):",
                    file->name());
                return false;
              }
            }
          } else {
            // Enums only generate C functions, so they can all go in one file
            // as dead stripping anything not used.
            if (file_generator.NumEnums() > 0) {
              std::unique_ptr<io::ZeroCopyOutputStream> output(context->Open(
                  NumberedObjCMFileName(filepath, file_number++)));
              io::Printer printer(output.get());
              file_generator.GenerateSourceForEnums(&printer);
              if (printer.failed()) {
                *error = absl::StrCat(
                    "error: internal error generating an enum "
                    "implementation(s):",
                    file->name());
                return false;
              }
            }

            for (size_t i = 0; i < file_generator.NumMessages(); ++i) {
              std::unique_ptr<io::ZeroCopyOutputStream> output(context->Open(
                  NumberedObjCMFileName(filepath, file_number++)));
              io::Printer printer(output.get());
              file_generator.GenerateSourceForMessage(i, &printer);
              if (printer.failed()) {
                *error = absl::StrCat(
                    "error: internal error generating an message "
                    "implementation:",
                    file->name(), "::", i);
                return false;
              }
            }
          }  // if (kExtensionsOnly) ... else (kAll)

          // Emit a separate numbered `.pbobjc.m` shard for each extension
          // (both file-scoped and message-scoped) so each extension can be
          // independently dead-stripped by the linker unless its C accessor
          // function is explicitly referenced.
          for (size_t i = 0; i < file_generator.NumExtensions(); ++i) {
            std::unique_ptr<io::ZeroCopyOutputStream> output(
                context->Open(NumberedObjCMFileName(filepath, file_number++)));
            io::Printer printer(output.get());
            file_generator.GenerateSourceForExtension(i, &printer);
            if (printer.failed()) {
              *error = absl::StrCat(
                  "error: internal error generating an extension "
                  "implementation:",
                  file->name(), "::", i);
              return false;
            }
          }
          break;
        }
      }  // switch (generation_options.experimental_multi_source_generation)
    }  // if (!headers_only && skip_impls.count(file->name()) == 0)
  }  // for(file : files)

  return true;
}

}  // namespace objectivec
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
