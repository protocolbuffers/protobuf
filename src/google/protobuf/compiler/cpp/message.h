// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#ifndef GOOGLE_PROTOBUF_COMPILER_CPP_MESSAGE_H__
#define GOOGLE_PROTOBUF_COMPILER_CPP_MESSAGE_H__

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/compiler/cpp/enum.h"
#include "google/protobuf/compiler/cpp/extension.h"
#include "google/protobuf/compiler/cpp/field.h"
#include "google/protobuf/compiler/cpp/field_layout.h"
#include "google/protobuf/compiler/cpp/helpers.h"
#include "google/protobuf/compiler/cpp/options.h"
#include "google/protobuf/compiler/cpp/parse_function_generator.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/io/printer.h"

// must be last
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace compiler {
namespace cpp {
class MessageGenerator {
 public:
  MessageGenerator(
      const Descriptor* descriptor,
      const absl::flat_hash_map<absl::string_view, std::string>& ignored,
      int index_in_file_messages, const Options& options);

  MessageGenerator(const MessageGenerator&) = delete;
  MessageGenerator& operator=(const MessageGenerator&) = delete;

  ~MessageGenerator() = default;

  int index_in_file_messages() const { return index_in_file_messages_; }

  // Append the two types of nested generators to the corresponding vector.
  void AddGenerators(
      std::vector<std::unique_ptr<EnumGenerator>>* enum_generators,
      std::vector<std::unique_ptr<ExtensionGenerator>>* extension_generators);

  // Generate definitions for this class and all its nested types.
  void GenerateClassDefinition(io::Printer* p);

  // Generate definitions of inline methods (placed at the end of the header
  // file).
  void GenerateInlineMethods(io::Printer* p);

  // Generate all non-inline methods for this class.
  void GenerateClassMethods(io::Printer* p);

  // Generate source file code that should go outside any namespace.
  void GenerateSourceInProto2Namespace(io::Printer* p);


  void GenerateInitDefaultSplitInstance(io::Printer* p);

  // Generate the constexpr constructor for constant initialization of the
  // default instance.
  void GenerateConstexprConstructor(io::Printer* p);

  void GenerateSourceDefaultInstance(io::Printer* p);

  void GenerateSchema(io::Printer* p, int offset);

  // Generate the field offsets array.  Returns the total number of entries
  // generated.
  size_t GenerateOffsets(io::Printer* p);

  const Descriptor* descriptor() const { return descriptor_; }

 private:
  using GeneratorFunction = FieldGeneratorBase::GeneratorFunction;
  enum class InitType { kConstexpr, kArena, kArenaCopy };

  std::vector<const FieldDescriptor*> AllFields() const;

  void GeneratePrivateHelpers(io::Printer* p);

  // Generate declarations and definitions of accessors for fields.
  void GenerateFieldAccessorDeclarations(io::Printer* p);
  void GenerateFieldAccessorPrivateHelpers(io::Printer* p);
  void GenerateFieldAccessorDefinitions(io::Printer* p);

  // Generate constructors and destructor.
  void GenerateStructors(io::Printer* p);

  void GenerateZeroInitFields(io::Printer* p) const;
  void GenerateCopyInitFields(io::Printer* p) const;

  void GenerateImplMemberInit(io::Printer* p, InitType init_type);

  void GenerateArenaEnabledCopyConstructor(io::Printer* p);

  // The compiler typically generates multiple copies of each constructor and
  // destructor: http://gcc.gnu.org/bugs.html#nonbugs_cxx
  // Placing common code in a separate method reduces the generated code size.
  //
  // Generate the shared constructor code.
  void GenerateSharedConstructorCode(io::Printer* p);

  // Generate the shared destructor code.
  void GenerateSharedDestructorCode(io::Printer* p);
  // Generate the arena-specific destructor code.
  void GenerateArenaDestructorCode(io::Printer* p);

  // Generate standard Message methods.
  void GenerateClear(io::Printer* p);
  void GenerateOneofClear(io::Printer* p);
  void GenerateVerifyDecl(io::Printer* p);
  void GenerateVerify(io::Printer* p);
  void GenerateAnnotationDecl(io::Printer* p);
  void GenerateSerializeWithCachedSizes(io::Printer* p);
  void GenerateSerializeWithCachedSizesToArray(io::Printer* p);
  void GenerateSerializeWithCachedSizesBody(io::Printer* p);
  void GenerateSerializeWithCachedSizesBodyShuffled(io::Printer* p);
  void GenerateByteSize(io::Printer* p);
  void GenerateInternalGenerateClassData(io::Printer* p);
  void GenerateClassData(io::Printer* p);
  void GenerateMapEntryClassDefinition(io::Printer* p);
  void GenerateAnyMethodDefinition(io::Printer* p);
  void GenerateImplDefinition(io::Printer* p);
  void GenerateSplitMembers(io::Printer* p);
  void GenerateSplitMethods(io::Printer* p);
  void GenerateSplitHelpers(io::Printer* p);
  void GenerateClassSpecificMergeImpl(io::Printer* p);
  void GenerateMergeImplForField(io::Printer* p, const FieldDescriptor* field,
                                 bool is_split, int cached_has_word_index);
  void GenerateCopyFrom(io::Printer* p);
  void GenerateSwap(io::Printer* p);
  void GenerateIsInitialized(io::Printer* p);
  bool NeedsIsInitialized();

  void EmitClearChunks(io::Printer* p, bool is_split);
  void EmitByteSizeChunks(io::Printer* p, bool is_split);
  // Returns true if `cached_has_bits` was populated.
  bool EmitMergeChunks(io::Printer* p, bool is_split);

  struct NewOpRequirements {
    // Some field is initialized to non-zero values. Eg string fields pointing
    // to default string.
    bool needs_memcpy = false;
    // Some field has logic that needs to run.
    bool needs_to_run_constructor = false;
  };
  NewOpRequirements GetNewOp() const;
  void GenerateNewOp(io::Printer* p) const;

  // Helpers for GenerateSerializeWithCachedSizes().
  //
  // cached_has_bit_index maintains that:
  //   cached_has_bits = _has_bits_[cached_has_bit_index]
  // for cached_has_bit_index >= 0
  void GenerateSerializeOneField(io::Printer* p, const FieldDescriptor* field,
                                 int cached_has_bits_index);
  // Generate a switch statement to serialize 2+ fields from the same oneof.
  // Or, if fields.size() == 1, just call GenerateSerializeOneField().
  void GenerateSerializeOneofFields(
      io::Printer* p, const std::vector<const FieldDescriptor*>& fields);
  void GenerateSerializeOneExtensionRange(io::Printer* p, int start, int end);
  void GenerateSerializeAllExtensions(io::Printer* p);

  // Generates has_foo() functions and variables for singular field has-bits.
  void GenerateSingularFieldHasBits(const FieldDescriptor* field,
                                    io::Printer* p);
  // Generates has_foo() functions and variables for oneof field has-bits.
  void GenerateOneofHasBits(io::Printer* p);
  // Generates has_foo_bar() functions for oneof members.
  void GenerateOneofMemberHasBits(const FieldDescriptor* field, io::Printer* p);
  // Generates the clear_foo() method for a field.
  void GenerateFieldClear(const FieldDescriptor* field, bool is_inline,
                          io::Printer* p);
  void GenerateCheckHasBitConsistency(io::Printer* p, absl::string_view prefix);

  // Returns true if any of the fields needs an `arena` variable containing
  // the current message's arena, reducing `GetArena()` call churn.
  bool RequiresArena(GeneratorFunction function, bool is_split) const;

  // Returns true if all fields are trivially copayble, and has no non-field
  // state (eg extensions).
  bool CanUseTrivialCopy() const;

  // Returns the level that this message needs ArenaDtor. If the message has
  // a field that is not arena-exclusive, it needs an ArenaDtor
  // (go/proto-destructor).
  //
  // - Returning kNone means we don't need to generate ArenaDtor.
  // - Returning kOnDemand means we need to generate ArenaDtor, but don't need
  //   to register ArenaDtor at construction. Such as when the message's
  //   ArenaDtor code is only for destructing inlined string.
  // - Returning kRequired means we meed to generate ArenaDtor and register it
  //   at construction.
  ArenaDtorNeeds NeedsArenaDestructor() const;

  bool ShouldGenerateEnclosingIf(const FieldDescriptor& field) const;

  // Destructor breakdown for `Msg::SharedDtor`:
  // - `shared_fields`: members and homogeneous oneofs handled by
  //   `MessageLite::SharedDtorImpl` (ordered with flat fields before recursive
  //   fields; using string member names so non-field members like
  //   `_impl_._extensions_` and oneof union members can be included).
  // - `custom_fields`: non-split fields that emit custom destruction code
  //   before tail-calling `SharedDtorImpl`.
  // - `custom_oneofs`: non-trivial oneofs that cannot share a single
  //   `SharedDtorKind` across all members.
  // - `split`: whether the message has split fields requiring `DestroySplit`.
  struct SharedDtorField {
    std::string name;
    std::optional<int> oneof_index;
  };
  struct SharedDtorMembers {
    std::vector<SharedDtorField> shared_fields;
    std::vector<const FieldDescriptor*> custom_fields;
    std::vector<const OneofDescriptor*> custom_oneofs;
    bool split = false;

    bool has_custom_code() const {
      return !custom_fields.empty() || !custom_oneofs.empty() || split;
    }
  };
  SharedDtorMembers GetSharedDtorMembers() const;
  void EmitSharedDtorTemplateArgs(io::Printer* p,
                                  const std::vector<SharedDtorField>& fields,
                                  bool check_has_bits) const;

  absl::flat_hash_map<absl::string_view, std::string> HasBitVars(
      const FieldDescriptor* field) const;
  std::vector<uint32_t> RequiredFieldsBitMask() const;

  // Helper functions to reduce nesting levels of deep Emit calls.
  void EmitCheckAndUpdateByteSizeForField(const FieldDescriptor* field,
                                          io::Printer* p) const;
  void EmitUpdateByteSizeForField(const FieldDescriptor* field, io::Printer* p,
                                  int& cached_has_word_index) const;

  void MaybeEmitUpdateCachedHasbits(const FieldDescriptor* field,
                                    io::Printer* p,
                                    int& cached_has_word_index) const;

  void EmitCheckAndSerializeField(const FieldDescriptor* field,
                                  io::Printer* p) const;
  template <typename T>
  void EmitOneofFields(io::Printer* p, const T& emitter) const;

  const Descriptor* descriptor_;
  int index_in_file_messages_;
  Options options_;
  FieldGeneratorTable field_generators_;

  std::vector<const EnumGenerator*> enum_generators_;
  std::vector<const ExtensionGenerator*> extension_generators_;
  int num_required_fields_ = 0;

  FieldLayout field_layout_;

  std::unique_ptr<ParseFunctionGenerator> parse_function_generator_;

  absl::flat_hash_map<absl::string_view, std::string> variables_;

};

}  // namespace cpp
}  // namespace compiler
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"

#endif  // GOOGLE_PROTOBUF_COMPILER_CPP_MESSAGE_H__
