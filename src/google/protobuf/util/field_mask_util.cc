// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/util/field_mask_util.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "absl/container/btree_map.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/log/die_if_null.h"
#include "absl/strings/ascii.h"
#include "absl/strings/str_join.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "absl/strings/strip.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/message.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace util {

using google::protobuf::FieldMask;

std::string FieldMaskUtil::ToString(const FieldMask& mask) {
  return absl::StrJoin(mask.paths(), ",");
}

void FieldMaskUtil::FromString(absl::string_view str, FieldMask* out) {
  out->Clear();
  for (absl::string_view path : absl::StrSplit(str, ',', absl::SkipEmpty())) {
    out->add_paths(path);
  }
}

bool FieldMaskUtil::SnakeCaseToCamelCase(absl::string_view input,
                                         std::string* output) {
  output->clear();
  bool after_underscore = false;
  for (char input_char : input) {
    if (!(absl::ascii_islower(input_char) || absl::ascii_isdigit(input_char) ||
          input_char == '_' || input_char == '.' || input_char == '*')) {
      return false;
    }
    if (after_underscore) {
      if (absl::ascii_islower(input_char)) {
        output->push_back(absl::ascii_toupper(input_char));
        after_underscore = false;
      } else {
        // The character after a "_" must be a lowercase letter.
        return false;
      }
    } else if (input_char == '_') {
      after_underscore = true;
    } else {
      output->push_back(input_char);
    }
  }
  if (after_underscore) {
    // Trailing "_".
    return false;
  }
  return true;
}

bool FieldMaskUtil::CamelCaseToSnakeCase(absl::string_view input,
                                         std::string* output) {
  output->clear();
  for (const char c : input) {
    if (c == '_') {
      // The field name must not contain "_"s.
      return false;
    }
    if (c >= 'A' && c <= 'Z') {
      output->push_back('_');
      output->push_back(c + 'a' - 'A');
    } else {
      output->push_back(c);
    }
  }
  return true;
}

bool FieldMaskUtil::ToJsonString(const FieldMask& mask, std::string* out) {
  out->clear();
  for (int i = 0; i < mask.paths_size(); ++i) {
    absl::string_view path = mask.paths(i);
    std::string camelcase_path;
    if (!SnakeCaseToCamelCase(path, &camelcase_path)) {
      out->clear();
      return false;
    }
    if (i > 0) {
      out->push_back(',');
    }
    out->append(camelcase_path);
  }
  return true;
}

bool FieldMaskUtil::FromJsonString(absl::string_view str, FieldMask* out) {
  out->Clear();
  for (absl::string_view path : absl::StrSplit(str, ',', absl::SkipEmpty())) {
    std::string snakecase_path;
    if (!CamelCaseToSnakeCase(path, &snakecase_path)) {
      return false;
    }
    out->add_paths(std::move(snakecase_path));
  }
  return true;
}

bool FieldMaskUtil::GetFieldDescriptors(
    const Descriptor* descriptor, absl::string_view path,
    std::vector<const FieldDescriptor*>* field_descriptors) {
  if (field_descriptors != nullptr) {
    field_descriptors->clear();
  }
  for (absl::string_view field_name : absl::StrSplit(path, '.')) {
    if (descriptor == nullptr) {
      return false;
    }
    const FieldDescriptor* field = descriptor->FindFieldByName(field_name);
    if (field == nullptr) {
      return false;
    }
    if (field_descriptors != nullptr) {
      field_descriptors->push_back(field);
    }
    if (!field->is_repeated() &&
        field->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
      descriptor = field->message_type();
    } else {
      descriptor = nullptr;
    }
  }
  return true;
}

void FieldMaskUtil::GetFieldMaskForAllFields(const Descriptor* descriptor,
                                             FieldMask* out) {
  for (int i = 0; i < descriptor->field_count(); ++i) {
    out->add_paths(descriptor->field(i)->name());
  }
}

namespace {
// A FieldMaskTree represents a FieldMask in a tree structure. For example,
// given a FieldMask "foo.bar,foo.baz,bar.baz", the FieldMaskTree will be:
//
//   [root] -+- foo -+- bar
//           |       |
//           |       +- baz
//           |
//           +- bar --- baz
//
// In the tree, each leaf node represents a field path.
class FieldMaskTree {
 public:
  FieldMaskTree() = default;
  FieldMaskTree(const FieldMaskTree&) = delete;
  FieldMaskTree& operator=(const FieldMaskTree&) = delete;
  ~FieldMaskTree() = default;

  void MergeFromFieldMask(const FieldMask& mask);
  void MergeToFieldMask(FieldMask* mask) const;

  // Add a field path into the tree. In a FieldMask, each field path matches
  // the specified field and also all its sub-fields. If the field path to
  // add is a sub-path of an existing field path in the tree (i.e., a leaf
  // node), it means the tree already matches the given path so nothing will
  // be added to the tree. If the path matches an existing non-leaf node in the
  // tree, that non-leaf node will be turned into a leaf node with all its
  // children removed because the path matches all the node's children.
  void AddPath(absl::string_view path);

  // Remove a path from the tree.
  // If the path is a sub-path of an existing field path in the tree, it means
  // we need to remove the existing field path and add all sub-paths except the
  // specified path (up to kMaxSubtractExpansionDepth total segments; deeper
  // sub-paths leave the existing wildcard leaf unchanged and return false). If
  // the path matches an existing node in the tree, this node will be removed.
  // Returns false if wildcard expansion was skipped due to the depth limit,
  // and true otherwise.
  bool RemovePath(absl::string_view path, const Descriptor* descriptor);

  // Removes all paths in `mask` from this tree after canonicalizing `mask` so
  // covered sub-paths are collapsed before removal.
  // Returns false if any path skipped wildcard expansion due to the depth
  // limit, and true otherwise.
  bool RemoveFromFieldMask(const FieldMask& mask, const Descriptor* descriptor);

  // Calculate the intersection of this tree with `other` and add all resulting
  // field paths into `out`.
  void IntersectToFieldMask(const FieldMaskTree& other, FieldMask* out) const;

  // Merge all fields specified by this tree from one message to another.
  void MergeMessage(const Message& source,
                    const FieldMaskUtil::MergeOptions& options,
                    Message* destination) {
    // Do nothing if the tree is empty.
    if (root_.children.empty()) {
      return;
    }
    MergeMessage(&root_, source, options, destination);
  }

  // Add required field path of the message to this tree based on current tree
  // structure. If a message is present in the tree, add the path of its
  // required field to the tree. This is to make sure that after trimming a
  // message with required fields are set, check IsInitialized() will not fail.
  void AddRequiredFieldPath(const Descriptor* descriptor) {
    // Do nothing if the tree is empty.
    if (root_.children.empty()) {
      return;
    }
    AddRequiredFieldPath(&root_, descriptor);
  }

  // Trims all fields not specified by this tree from the given message.
  // Returns true if the message is modified.
  bool TrimMessage(Message* message) {
    // Do nothing if the tree is empty.
    if (root_.children.empty()) {
      return false;
    }
    return TrimMessage(&root_, message);
  }

  struct Node {
    Node() = default;
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    ~Node() { ClearChildren(); }

    // Note: This function avoids recursion (including implicitly through the
    // Node dtors), making it stack-safe even on very deep trees.
    void ClearChildren() {
      // This is a DFS traversal that will:
      // 1. Move all of the children from current node into the stack.
      // 2. Clear the children vector (which is all nullptrs at this point).
      // 3. Drop the Node. This will cause the destructor to be called which
      //    will reenter ClearChildren(), but immediately bail out because the
      //    children vector is empty.
      if (children.empty()) return;
      std::vector<std::unique_ptr<Node>> stack;
      for (auto& name_and_child : children) {
        stack.push_back(std::move(name_and_child.second));
      }
      // Reset the vector to zero size (still has unique_ptrs of nullptr here).
      children.clear();

      while (!stack.empty()) {
        std::unique_ptr<Node> current = std::move(stack.back());
        stack.pop_back();
        for (auto& name_and_child : current->children) {
          stack.push_back(std::move(name_and_child.second));
        }
        // Reset the vector to zero size (still has unique_ptrs of nullptr
        // here).
        current->children.clear();
      }
    }

    absl::btree_map<std::string, std::unique_ptr<Node>> children;
  };

  // Merge all fields specified by a sub-tree from one message to another.
  void MergeMessage(const Node* node, const Message& source,
                    const FieldMaskUtil::MergeOptions& options,
                    Message* destination);

  // Add required field path of the message to this tree based on current tree
  // structure. If a message is present in the tree, add the path of its
  // required field to the tree. This is to make sure that after trimming a
  // message with required fields are set, check IsInitialized() will not fail.
  void AddRequiredFieldPath(Node* node, const Descriptor* descriptor);

  // Trims all fields not specified by this sub-tree from the given message.
  // Returns true if the message is actually modified
  bool TrimMessage(const Node* node, Message* message);

  Node root_;
};

void FieldMaskTree::MergeFromFieldMask(const FieldMask& mask) {
  for (int i = 0; i < mask.paths_size(); ++i) {
    AddPath(mask.paths(i));
  }
}

namespace {

// Calls `f` on every leaf path in the intersection of `root1` and `root2`,
// or every leaf path in `root1` when `root2` is nullptr.
template <typename F>
void ForEachLeaf(const FieldMaskTree::Node* root1,
                 const FieldMaskTree::Node* root2, F&& f) {
  if (root1->children.empty() ||
      (root2 != nullptr && root2->children.empty())) {
    return;
  }

  struct StackElement {
    const FieldMaskTree::Node* node1;
    const FieldMaskTree::Node* node2;
    absl::string_view segment;
    size_t prefix_length;
  };

  std::string current_path;
  std::vector<StackElement> stack;
  stack.push_back(StackElement{root1, root2, "", 0});

  while (!stack.empty()) {
    StackElement next = stack.back();
    stack.pop_back();
    current_path.resize(next.prefix_length);
    if (!current_path.empty()) {
      current_path.push_back('.');
    }
    if (!next.segment.empty()) {
      current_path.append(next.segment.data(), next.segment.size());
    }

    const FieldMaskTree::Node* node1 = next.node1;
    const FieldMaskTree::Node* node2 = next.node2;
    if (node2 != nullptr) {
      if (node1->children.empty()) {
        node1 = node2;
        node2 = nullptr;
      } else if (node2->children.empty()) {
        node2 = nullptr;
      }
    }

    if (node2 == nullptr) {
      if (node1->children.empty()) {
        if (!current_path.empty()) {
          f(absl::string_view(current_path));
        }
      } else {
        // Iterate in reverse order to maintain the order of the field mask (we
        // want the next pop to be the first child not the last child).
        for (auto it = node1->children.crbegin(); it != node1->children.crend();
             ++it) {
          stack.push_back(StackElement{it->second.get(), nullptr, it->first,
                                       current_path.size()});
        }
      }
    } else {
      // Iterate the smaller map in reverse order to maintain sorted field mask
      // order while minimizing lookups.
      const auto& smaller = node1->children.size() <= node2->children.size()
                                ? node1->children
                                : node2->children;
      const auto& larger = node1->children.size() <= node2->children.size()
                               ? node2->children
                               : node1->children;
      for (auto it = smaller.crbegin(); it != smaller.crend(); ++it) {
        auto other_it = larger.find(it->first);
        if (other_it != larger.end()) {
          stack.push_back(StackElement{it->second.get(), other_it->second.get(),
                                       it->first, current_path.size()});
        }
      }
    }
  }
}

}  // namespace

void FieldMaskTree::MergeToFieldMask(FieldMask* mask) const {
  ForEachLeaf(&root_, nullptr,
              [mask](absl::string_view path) { mask->add_paths(path); });
}

void FieldMaskTree::AddPath(absl::string_view path) {
  bool new_branch = false;
  Node* node = &root_;
  for (absl::string_view node_name : absl::StrSplit(path, '.')) {
    if (!new_branch && node != &root_ && node->children.empty()) {
      // Path matches an existing leaf node. This means the path is already
      // covered by this tree (for example, adding "foo.bar.baz" to a tree
      // which already contains "foo.bar").
      return;
    }
    std::unique_ptr<Node>& child = node->children[node_name];
    if (child == nullptr) {
      new_branch = true;
      child = std::make_unique<Node>();
    }
    node = child.get();
  }
  if (!node->children.empty()) {
    node->ClearChildren();
  }
}

// Bounds wildcard leaf expansion in RemovePath to match Protobuf's default
// recursion limit of 100, keeping worst-case sibling expansion linear in input
// size on cyclic schemas.
constexpr size_t kMaxSubtractExpansionDepth = 100;

bool FieldMaskTree::RemovePath(absl::string_view path,
                               const Descriptor* descriptor) {
  if (root_.children.empty()) {
    // Nothing to be removed from an empty tree. We shortcut it here so an empty
    // tree won't be interpreted as a field mask containing all fields by the
    // code below.
    return true;
  }
  std::vector<absl::string_view> parts = absl::StrSplit(path, '.');
  if (parts.empty()) {
    return true;
  }
  // Validate the entire path up front and collect each segment's descriptor
  // before mutating the tree, so invalid paths never expand wildcard leaves.
  std::vector<const Descriptor*> descriptors(parts.size());
  const Descriptor* current_descriptor = descriptor;
  for (size_t i = 0; i < parts.size(); ++i) {
    descriptors[i] = current_descriptor;
    const FieldDescriptor* field_descriptor =
        current_descriptor->FindFieldByName(parts[i]);
    if (field_descriptor == nullptr ||
        (field_descriptor->cpp_type() != FieldDescriptor::CPPTYPE_MESSAGE &&
         i != parts.size() - 1)) {
      // Invalid path.
      return true;
    }
    current_descriptor = field_descriptor->message_type();
  }

  std::vector<Node*> nodes(parts.size());
  Node* node = &root_;
  for (size_t i = 0; i < parts.size(); ++i) {
    nodes[i] = node;
    if (node->children.empty()) {
      if (parts.size() > kMaxSubtractExpansionDepth) {
        return false;
      }
      for (int j = 0; j < descriptors[i]->field_count(); ++j) {
        node->children[descriptors[i]->field(j)->name()] =
            std::make_unique<Node>();
      }
    }
    auto it = node->children.find(parts[i]);
    if (it == node->children.end()) return true;
    node = it->second.get();
  }
  // Remove path.
  for (int i = parts.size() - 1; i >= 0; i--) {
    nodes[i]->children.erase(parts[i]);
    if (!nodes[i]->children.empty()) {
      break;
    }
  }
  return true;
}

bool FieldMaskTree::RemoveFromFieldMask(const FieldMask& mask,
                                        const Descriptor* descriptor) {
  FieldMaskTree mask_tree;
  for (int i = 0; i < mask.paths_size(); ++i) {
    absl::string_view path = mask.paths(i);
    // Leading empty segments (e.g. ".foo") are always invalid field names and
    // would be dropped by ForEachLeaf if inserted into the tree.
    if (path.empty() || path.front() == '.') {
      continue;
    }
    mask_tree.AddPath(path);
  }
  bool ok = true;
  ForEachLeaf(&mask_tree.root_, nullptr, [&](absl::string_view path) {
    if (!RemovePath(path, descriptor)) {
      ok = false;
    }
  });
  return ok;
}

void FieldMaskTree::IntersectToFieldMask(const FieldMaskTree& other,
                                         FieldMask* out) const {
  ForEachLeaf(&root_, &other.root_,
              [out](absl::string_view path) { out->add_paths(path); });
}

void FieldMaskTree::MergeMessage(const Node* node, const Message& source,
                                 const FieldMaskUtil::MergeOptions& options,
                                 Message* destination) {
  ABSL_DCHECK(!node->children.empty());
  const Reflection* source_reflection = source.GetReflection();
  const Reflection* destination_reflection = destination->GetReflection();
  const Descriptor* descriptor = source.GetDescriptor();
  for (const auto& kv : node->children) {
    absl::string_view field_name = kv.first;
    const Node* child = kv.second.get();
    const FieldDescriptor* field = descriptor->FindFieldByName(field_name);
    if (field == nullptr) {
      ABSL_LOG(ERROR) << "Cannot find field \"" << field_name
                      << "\" in message " << descriptor->full_name();
      continue;
    }
    if (!child->children.empty()) {
      // Sub-paths are only allowed for singular message fields.
      if (field->is_repeated() ||
          field->cpp_type() != FieldDescriptor::CPPTYPE_MESSAGE) {
        ABSL_LOG(ERROR) << "Field \"" << field_name << "\" in message "
                        << descriptor->full_name()
                        << " is not a singular message field and cannot "
                        << "have sub-fields.";
        continue;
      }
      if (!options.materialize_even_if_unset_on_source() &&
          !source_reflection->HasField(source, field) &&
          !destination_reflection->HasField(*destination, field)) {
        // If the message field is not present in both source and destination,
        // skip recursing so we don't create unnecessary empty messages.
        continue;
      }
      MergeMessage(child, source_reflection->GetMessage(source, field), options,
                   destination_reflection->MutableMessage(destination, field));
      continue;
    }
    if (!field->is_repeated()) {
      switch (field->cpp_type()) {
#define COPY_VALUE(TYPE, Name)                                              \
  case FieldDescriptor::CPPTYPE_##TYPE: {                                   \
    if (source_reflection->HasField(source, field)) {                       \
      destination_reflection->Set##Name(                                    \
          destination, field, source_reflection->Get##Name(source, field)); \
    } else {                                                                \
      destination_reflection->ClearField(destination, field);               \
    }                                                                       \
    break;                                                                  \
  }
        COPY_VALUE(BOOL, Bool)
        COPY_VALUE(INT32, Int32)
        COPY_VALUE(INT64, Int64)
        COPY_VALUE(UINT32, UInt32)
        COPY_VALUE(UINT64, UInt64)
        COPY_VALUE(FLOAT, Float)
        COPY_VALUE(DOUBLE, Double)
        COPY_VALUE(ENUM, EnumValue)
        COPY_VALUE(STRING, String)
#undef COPY_VALUE
        case FieldDescriptor::CPPTYPE_MESSAGE: {
          if (options.replace_message_fields()) {
            destination_reflection->ClearField(destination, field);
          }
          if (source_reflection->HasField(source, field)) {
            destination_reflection->MutableMessage(destination, field)
                ->MergeFrom(source_reflection->GetMessage(source, field));
          }
          break;
        }
      }
    } else {
      if (options.replace_repeated_fields()) {
        destination_reflection->ClearField(destination, field);
      }
      switch (field->cpp_type()) {
#define COPY_REPEATED_VALUE(TYPE, Name)                            \
  case FieldDescriptor::CPPTYPE_##TYPE: {                          \
    int size = source_reflection->FieldSize(source, field);        \
    for (int i = 0; i < size; ++i) {                               \
      destination_reflection->Add##Name(                           \
          destination, field,                                      \
          source_reflection->GetRepeated##Name(source, field, i)); \
    }                                                              \
    break;                                                         \
  }
        COPY_REPEATED_VALUE(BOOL, Bool)
        COPY_REPEATED_VALUE(INT32, Int32)
        COPY_REPEATED_VALUE(INT64, Int64)
        COPY_REPEATED_VALUE(UINT32, UInt32)
        COPY_REPEATED_VALUE(UINT64, UInt64)
        COPY_REPEATED_VALUE(FLOAT, Float)
        COPY_REPEATED_VALUE(DOUBLE, Double)
        COPY_REPEATED_VALUE(ENUM, EnumValue)
        COPY_REPEATED_VALUE(STRING, String)
#undef COPY_REPEATED_VALUE
        case FieldDescriptor::CPPTYPE_MESSAGE: {
          int size = source_reflection->FieldSize(source, field);
          for (int i = 0; i < size; ++i) {
            destination_reflection->AddMessage(destination, field)
                ->MergeFrom(
                    source_reflection->GetRepeatedMessage(source, field, i));
          }
          break;
        }
      }
    }
  }
}

void FieldMaskTree::AddRequiredFieldPath(Node* node,
                                         const Descriptor* descriptor) {
  const int32_t field_count = descriptor->field_count();
  for (int index = 0; index < field_count; ++index) {
    const FieldDescriptor* field = descriptor->field(index);
    if (field->is_required()) {
      absl::string_view node_name = field->name();
      std::unique_ptr<Node>& child = node->children[node_name];
      if (child == nullptr) {
        // Add required field path to the tree
        child = std::make_unique<Node>();
      } else if (child->children.empty()) {
        // If the required field is in the tree and does not have any children,
        // do nothing.
        continue;
      }
      // Add required field in the children to the tree if the field is message.
      if (field->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
        AddRequiredFieldPath(child.get(), field->message_type());
      }
    } else if (field->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
      auto it = node->children.find(field->name());
      if (it != node->children.end()) {
        // Add required fields in the children to the
        // tree if the field is a message and present in the tree.
        Node* child = it->second.get();
        if (!child->children.empty()) {
          AddRequiredFieldPath(child, field->message_type());
        }
      }
    }
  }
}

bool FieldMaskTree::TrimMessage(const Node* node, Message* message) {
  ABSL_DCHECK(!node->children.empty());
  const Reflection* reflection = message->GetReflection();
  const Descriptor* descriptor = message->GetDescriptor();
  const int32_t field_count = descriptor->field_count();
  bool modified = false;
  for (int index = 0; index < field_count; ++index) {
    const FieldDescriptor* field = descriptor->field(index);
    auto it = node->children.find(field->name());
    if (it == node->children.end()) {
      if (field->is_repeated()) {
        if (reflection->FieldSize(*message, field) != 0) {
          modified = true;
        }
      } else {
        if (reflection->HasField(*message, field)) {
          modified = true;
        }
      }
      reflection->ClearField(message, field);
    } else {
      if (field->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
        Node* child = it->second.get();
        if (!child->children.empty() && reflection->HasField(*message, field)) {
          if (field->is_repeated()) {
            for (int i = 0; i < reflection->FieldSize(*message, field); ++i) {
              bool nestedMessageChanged = TrimMessage(
                  child, reflection->MutableRepeatedMessage(message, field, i));
              modified = nestedMessageChanged || modified;
            }
          } else {
            bool nestedMessageChanged =
                TrimMessage(child, reflection->MutableMessage(message, field));
            modified = nestedMessageChanged || modified;
          }
        }
      }
    }
  }
  return modified;
}

}  // namespace

void FieldMaskUtil::ToCanonicalForm(const FieldMask& mask, FieldMask* out) {
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask);
  out->Clear();
  tree.MergeToFieldMask(out);
}

void FieldMaskUtil::Union(const FieldMask& mask1, const FieldMask& mask2,
                          FieldMask* out) {
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask1);
  tree.MergeFromFieldMask(mask2);
  out->Clear();
  tree.MergeToFieldMask(out);
}

void FieldMaskUtil::Intersect(const FieldMask& mask1, const FieldMask& mask2,
                              FieldMask* out) {
  FieldMaskTree tree1, tree2;
  tree1.MergeFromFieldMask(mask1);
  tree2.MergeFromFieldMask(mask2);
  out->Clear();
  tree1.IntersectToFieldMask(tree2, out);
}

bool FieldMaskUtil::Subtract(const Descriptor* descriptor,
                             const FieldMask& mask1, const FieldMask& mask2,
                             FieldMask* out) {
  if (mask1.paths().empty()) {
    out->Clear();
    return true;
  }
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask1);
  const bool ok = tree.RemoveFromFieldMask(mask2, descriptor);
  out->Clear();
  tree.MergeToFieldMask(out);
  return ok;
}

bool FieldMaskUtil::IsPathInFieldMask(absl::string_view path,
                                      const FieldMask& mask) {
  for (int i = 0; i < mask.paths_size(); ++i) {
    absl::string_view current = path;
    absl::string_view mask_path = mask.paths(i);
    if (current == mask_path) {
      return true;
    }
    // Also check whether mask.paths(i) is a prefix of path.
    if (mask_path.length() < current.length() &&
        absl::ConsumePrefix(&current, mask_path) &&
        absl::ConsumePrefix(&current, ".")) {
      return true;
    }
  }
  return false;
}

void FieldMaskUtil::MergeMessageTo(const Message& source, const FieldMask& mask,
                                   const MergeOptions& options,
                                   Message* destination) {
  ABSL_CHECK(source.GetDescriptor() == destination->GetDescriptor());
  // Build a FieldMaskTree and walk through the tree to merge all specified
  // fields.
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask);
  tree.MergeMessage(source, options, destination);
}

bool FieldMaskUtil::TrimMessage(const FieldMask& mask, Message* message) {
  // Build a FieldMaskTree and walk through the tree to merge all specified
  // fields.
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask);
  return tree.TrimMessage(ABSL_DIE_IF_NULL(message));
}

bool FieldMaskUtil::TrimMessage(const FieldMask& mask, Message* message,
                                const TrimOptions& options) {
  // Build a FieldMaskTree and walk through the tree to merge all specified
  // fields.
  FieldMaskTree tree;
  tree.MergeFromFieldMask(mask);
  // If keep_required_fields is true, implicitly add required fields of
  // a message present in the tree to prevent from trimming.
  if (options.keep_required_fields()) {
    tree.AddRequiredFieldPath(ABSL_DIE_IF_NULL(message->GetDescriptor()));
  }
  return tree.TrimMessage(ABSL_DIE_IF_NULL(message));
}

}  // namespace util
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
