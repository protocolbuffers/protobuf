// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <utility>

#include "google/protobuf/descriptor.pb.h"
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "absl/algorithm/container.h"
#include "absl/functional/any_invocable.h"
#include "absl/log/absl_check.h"
#include "absl/log/absl_log.h"
#include "absl/strings/cord.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/str_replace.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/arena.h"
#include "google/protobuf/class_data.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/descriptor_database.h"
#include "google/protobuf/descriptor_visitor.h"
#include "google/protobuf/dynamic_message.h"
#include "google/protobuf/generated_message_tctable_decl.h"
#include "google/protobuf/generated_message_tctable_gen.h"
#include "google/protobuf/generated_message_tctable_impl.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/zero_copy_stream.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/message_lite.h"
#include "google/protobuf/message_traits.h"
#include "google/protobuf/parse_context.h"
#include "google/protobuf/port.h"
#include "google/protobuf/private_access.h"
#include "google/protobuf/test_protos/repeated_ptr_field_test.pb.h"
#include "google/protobuf/test_protos/tctable_long_name_test.pb.h"
#include "google/protobuf/unittest.pb.h"
#include "google/protobuf/wire_format_lite.h"


// clang-format off
#include "google/protobuf/port_def.inc"
// clang-format on

namespace google {
namespace protobuf {
namespace internal {

namespace {

using ::proto2_unittest::NestedTestAllTypes;
using ::proto2_unittest::TestAllTypes;
using ::testing::AnyOf;
using ::testing::ElementsAreArray;
using ::testing::Eq;
using ::testing::Not;
using ::testing::Optional;

// The fast parser's dispatch table Xors two bytes of incoming data with
// the data in TcFieldData, so we reproduce that here:
TcFieldData Xor2SerializedBytes(TcFieldData tfd, const char* ptr) {
  uint64_t twobytes = 0xFF & ptr[0];
  twobytes |= (0xFF & ptr[1]) << 8;
  tfd.data ^= twobytes;
  return tfd;
}

std::optional<const char*> fallback_ptr_received;
std::optional<uint64_t> fallback_hasbits_received;
std::optional<uint64_t> fallback_tag_received;
PROTOBUF_CC const char* FastParserGaveUp(
    ::google::protobuf::MessageLite*, const char* ptr, ::google::protobuf::internal::ParseContext*,
    ::google::protobuf::internal::TcFieldData data,
    const ::google::protobuf::internal::TcParseTableBase*, uint64_t hasbits) {
  fallback_ptr_received = ptr;
  fallback_hasbits_received = hasbits;
  fallback_tag_received = data.tag();
  return nullptr;
}

// To test that we aren't storing too much data, we set up a fake message area
// and fill all its bytes with kDND.
constexpr char kDND = 0x5A;  // "Do Not Disturb"

// To retrieve data and see if it matches what we expect, we have this routine
// which simultaneously reads the data we want, and sets it back to what it was
// before the test, that is, to kDND.  This makes it easier to test at the end
// that all the original data is undisturbed.
template <typename T>
T ReadAndReset(char* p) {
  T result;
  memcpy(&result, p, sizeof(result));
  memset(p, kDND, sizeof(result));
  return result;
}

void NoOpMergeToFrom(MessageLite& to, const MessageLite& from_msg) {}
void NoOpDestroyMessage(MessageLite& msg) {}
void NoOpClearFunc(MessageLite& msg) {}
size_t NoOpByteSizeLongFunc(const MessageLite&) { return 0; }
uint8_t* NoOpSerializeFunc(const MessageLite& msg, uint8_t* ptr,
                           io::EpsCopyOutputStream* stream) {
  return ptr;
}

TEST(FastVarints, NameHere) {
  constexpr uint8_t kHasBitsOffset = 4;
  constexpr uint8_t kHasBitIndex = 0;
  constexpr uint8_t kFieldOffset = 24;

  const ClassData class_data(nullptr, &NoOpMergeToFrom, MessageCreator(),
                             &NoOpDestroyMessage, &NoOpClearFunc,
                             &NoOpByteSizeLongFunc, &NoOpSerializeFunc,
                             /*cached_size_offset=*/16, "type_name");

  const TcParseTable<0, 1, 0, 0, 2> parse_table = {
      {
          kHasBitsOffset,  //
          0,               // no _extensions_
          1,
          0,  // max_field_number, fast_idx_mask
          offsetof(decltype(parse_table), field_lookup_table),
          0xFFFFFFFF - 1,  // skipmap
          offsetof(decltype(parse_table), field_entries),
          1,                              // num_field_entries
          0,                              // num_aux_entries
          0,                              // no aux_entries
          sizeof(decltype(parse_table)),  // sizeof_self
          &class_data,
          nullptr,           // post_loop_handler
          FastParserGaveUp,  // fallback
      },
      // Fast Table:
      {{
          // optional int32 field = 1;
          {TcParser::SingularVarintNoZag1<::uint32_t, kFieldOffset,
                                          kHasBitIndex>(),
           {/* coded_tag= */ 8, kHasBitIndex, /* aux_idx= */ 0, kFieldOffset}},
      }},
      // Field Lookup Table:
      {{65535, 65535}},
      // Field Entries:
      {{
          // This is set to kFkNone to force MiniParse to call the fallback
          {kFieldOffset, kHasBitsOffset + 0, 0, (field_layout::kFkNone)},
      }},
      // no aux_entries
      // no field_names
  };
  uint8_t serialize_buffer[64];

  for (int size : {8, 32, 64}) {
    SCOPED_TRACE(size);
    auto next_i = [](uint64_t i) {
      // if i + 1 is a power of two, return that.
      // (This will also match when i == -1, but for this loop we know that will
      // not happen.)
      if ((i & (i + 1)) == 0) return i + 1;
      // otherwise, i is already a power of two, so advance to one less than the
      // next power of two.
      return i + (i - 1);
    };
    for (uint64_t i = 0; i + 1 != 0; i = next_i(i)) {
      SCOPED_TRACE(i);
      enum OverlongKind { kNotOverlong, kOverlong, kOverlongWithDroppedBits };
      for (OverlongKind overlong :
           {kNotOverlong, kOverlong, kOverlongWithDroppedBits}) {
        SCOPED_TRACE(overlong);
        alignas(16) char fake_msg[64] = {
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
            kDND, kDND, kDND, kDND, kDND, kDND, kDND, kDND,  //
        };
        memset(&fake_msg[kHasBitsOffset], 0, sizeof(uint32_t));

        auto serialize_ptr = WireFormatLite::WriteUInt64ToArray(
            /* field_number= */ 1, i, serialize_buffer);

        if (overlong == kOverlong || overlong == kOverlongWithDroppedBits) {
          // 1 for the tag plus 10 for the value
          while (serialize_ptr - serialize_buffer < 11) {
            serialize_ptr[-1] |= 0x80;
            *serialize_ptr++ = 0;
          }
          if (overlong == kOverlongWithDroppedBits) {
            // For this one we add some unused bits to the last byte.
            // They should be dropped. Bits 1-6 are dropped. Bit 0 is used and
            // bit 7 is checked for continuation.
            serialize_ptr[-1] |= 0b0111'1110;
          }
        }

        absl::string_view serialized{
            reinterpret_cast<char*>(&serialize_buffer[0]),
            static_cast<size_t>(serialize_ptr - serialize_buffer)};

        const char* ptr = nullptr;
        const char* end_ptr = nullptr;
        ParseContext ctx(io::CodedInputStream::GetDefaultRecursionLimit(),
                         /* aliasing= */ false, &ptr, serialized);
#if 0  // FOR_DEBUGGING
      ABSL_LOG(ERROR) << "size=" << size << " i=" << i << " ptr points to "  //
                      << +ptr[0] << "," << +ptr[1] << ","                    //
                      << +ptr[2] << "," << +ptr[3] << ","                    //
                      << +ptr[4] << "," << +ptr[5] << ","                    //
                      << +ptr[6] << "," << +ptr[7] << ","                    //
                      << +ptr[8] << "," << +ptr[9] << "," << +ptr[10] << "\n";
#endif
        TailCallParseFunc fn = nullptr;
        switch (size) {
          case 8:
            fn = &TcParser::FastV8S1;
            break;
          case 32:
            fn = &TcParser::FastV32S1;
            break;
          case 64:
            fn = &TcParser::FastV64S1;
            break;
        }
        fallback_ptr_received = std::nullopt;
        fallback_hasbits_received = std::nullopt;
        fallback_tag_received = std::nullopt;
        end_ptr = fn(reinterpret_cast<MessageLite*>(fake_msg), ptr, &ctx,
                     Xor2SerializedBytes(parse_table.fast_entries[0].bits, ptr),
                     &parse_table.header, /*hasbits=*/0);
        switch (size) {
          case 8: {
            if (end_ptr == nullptr) {
              // If end_ptr is nullptr, that means the FastParser gave up and
              // tried to pass control to MiniParse.... which is expected
              // anytime we encounter something other than 0 or 1 encodings.
              // (Since FastV8S1 is only used for `bool` fields.)
              if (overlong == kNotOverlong) {
                EXPECT_NE(i, true);
                EXPECT_NE(i, false);
              }
              EXPECT_THAT(fallback_hasbits_received, Optional(0));
              // Like the mini-parser functions, and unlike the fast-parser
              // functions, the fallback receives a ptr already incremented past
              // the tag, and receives the actual tag in the `data` parameter.
              EXPECT_THAT(fallback_ptr_received, Optional(ptr + 1));
              EXPECT_THAT(fallback_tag_received, Optional(0x7F & *ptr));
              continue;
            }
            ASSERT_EQ(end_ptr - ptr, serialized.size());

            auto actual_field = ReadAndReset<uint8_t>(&fake_msg[kFieldOffset]);
            EXPECT_EQ(actual_field, static_cast<decltype(actual_field)>(i))  //
                << " hex: " << absl::StrCat(absl::Hex(actual_field));
          }; break;
          case 32: {
            ASSERT_TRUE(end_ptr);
            ASSERT_EQ(end_ptr - ptr, serialized.size());

            auto actual_field = ReadAndReset<uint32_t>(&fake_msg[kFieldOffset]);
            EXPECT_EQ(actual_field, static_cast<decltype(actual_field)>(i))  //
                << " hex: " << absl::StrCat(absl::Hex(actual_field));
          }; break;
          case 64: {
            ASSERT_EQ(end_ptr - ptr, serialized.size());

            auto actual_field = ReadAndReset<uint64_t>(&fake_msg[kFieldOffset]);
            EXPECT_EQ(actual_field, static_cast<decltype(actual_field)>(i))  //
                << " hex: " << absl::StrCat(absl::Hex(actual_field));
          }; break;
        }
        EXPECT_TRUE(!fallback_ptr_received);
        EXPECT_TRUE(!fallback_hasbits_received);
        EXPECT_TRUE(!fallback_tag_received);
        auto hasbits = ReadAndReset<uint32_t>(&fake_msg[kHasBitsOffset]);
        EXPECT_EQ(hasbits, 1 << kHasBitIndex);

        int offset = 0;
        for (char ch : fake_msg) {
          EXPECT_EQ(ch, kDND) << " corruption of message at offset " << offset;
          ++offset;
        }
      }
    }
  }
}

MATCHER_P3(IsEntryForFieldNum, table, field_num, field_numbers_table,
           absl::StrCat(negation ? "isn't " : "",
                        "the field entry for field number ", field_num)) {
  if (arg == nullptr) {
    *result_listener << "which is nullptr";
    return false;
  }
  // Use the entry's index to compare field numbers.
  size_t index = static_cast<const TcParseTableBase::FieldEntry*>(arg) -
                 &table->field_entries[0];
  uint32_t actual_field_num = field_numbers_table[index];
  if (actual_field_num != field_num) {
    *result_listener << "which is the entry for " << actual_field_num;
    return false;
  }
  return true;
}

TEST(IsEntryForFieldNumTest, Matcher) {
  // clang-format off
  TcParseTable<0, 3, 0, 0, 2> table = {
      // header:
      {
          0, 0,  // has_bits_offset, extensions
          0,     // max_field_number
          0,     // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF - 7,           // 7 = fields 1, 2, and 3.
          0,                        // no field_entries
          0,                        // num_field_entries
          0, 0,                     // num_aux_entries, aux_offset,
          sizeof(decltype(table)),  // sizeof_self
          nullptr,                  // default instance
          nullptr,                  // post_loop_handler
          nullptr,                  // fallback function
      }};
  // clang-format on
  int table_field_numbers[] = {1, 2, 3};
  table.field_lookup_table = {{65535, 65535}};

  auto& entries = table.field_entries;
  EXPECT_THAT(&entries[0], IsEntryForFieldNum(&table, 1, table_field_numbers));
  EXPECT_THAT(&entries[2], IsEntryForFieldNum(&table, 3, table_field_numbers));
  EXPECT_THAT(&entries[1],
              Not(IsEntryForFieldNum(&table, 3, table_field_numbers)));

  EXPECT_THAT(nullptr, Not(IsEntryForFieldNum(&table, 1, table_field_numbers)));
}

}  // namespace

class FindFieldEntryTest : public ::testing::Test {
 public:
  // Calls the private `FindFieldEntry` function.
  static const TcParseTableBase::FieldEntry* FindFieldEntry(
      const TcParseTableBase* table, uint32_t field_num) {
    return TcParser::FindFieldEntry(table, field_num);
  }
  template <size_t kFastTableSizeLog2, size_t kNumEntries, size_t kNumFieldAux,
            size_t kNameTableSize, size_t kFieldLookupTableSize>
  static const TcParseTableBase::FieldEntry* FindFieldEntry(
      const TcParseTable<kFastTableSizeLog2, kNumEntries, kNumFieldAux,
                         kNameTableSize, kFieldLookupTableSize>& table,
      uint32_t tag) {
    return TcParser::FindFieldEntry(&table.header, tag);
  }

  // Calls the private `FieldName` function.
  template <size_t kFastTableSizeLog2, size_t kNumEntries, size_t kNumFieldAux,
            size_t kNameTableSize, size_t kFieldLookupTableSize>
  static absl::string_view FieldName(
      const TcParseTable<kFastTableSizeLog2, kNumEntries, kNumFieldAux,
                         kNameTableSize, kFieldLookupTableSize>& table,
      const TcParseTableBase::FieldEntry* entry) {
    return TcParser::FieldName(&table.header, entry);
  }

  static int FieldNumber(const TcParseTableBase* table, size_t index) {
    return TcParser::FieldNumber(table, table->field_entries_begin() + index);
  }

  // Calls the private `MessageName` function.
  template <size_t kFastTableSizeLog2, size_t kNumEntries, size_t kNumFieldAux,
            size_t kNameTableSize, size_t kFieldLookupTableSize>
  static absl::string_view MessageName(
      const TcParseTable<kFastTableSizeLog2, kNumEntries, kNumFieldAux,
                         kNameTableSize, kFieldLookupTableSize>& table) {
    return TcParser::MessageName(&table.header);
  }

  // Returns the number of fields scanned during a small scan.
  static constexpr int small_scan_size() { return TcParser::kMtSmallScanSize; }
};

TEST_F(FindFieldEntryTest, FieldNumberWorksForAllFields) {
  // Look at all types registered in the binary and verify that field number
  // calculation works for all the fields.
  auto* gen_db = DescriptorPool::internal_generated_database();
  std::vector<std::string> all_file_names;
  ASSERT_TRUE(gen_db->FindAllFileNames(&all_file_names));

  for (const auto& filename : all_file_names) {
    SCOPED_TRACE(filename);
    const auto* file =
        DescriptorPool::generated_pool()->FindFileByName(filename);
    VisitDescriptors(*file, [&](const Descriptor& desc) {
      SCOPED_TRACE(desc.full_name());
      const auto* prototype =
          MessageFactory::generated_factory()->GetPrototype(&desc);
      const auto* tc_table =
          internal::GetClassData(*prototype)->GetTcParseTable();

      std::vector<int> sorted_field_numbers;
      for (auto* field : internal::FieldRange(&desc)) {
        sorted_field_numbers.push_back(field->number());
      }
      absl::c_sort(sorted_field_numbers);

      for (int i = 0; i < desc.field_count(); ++i) {
        EXPECT_EQ(FieldNumber(tc_table, i), sorted_field_numbers[i]);
      }
    });
  }
}

TEST_F(FindFieldEntryTest, SequentialFieldRange) {
  // Look up fields that are within the range of `lookup_table_offset`.
  // clang-format off
  TcParseTable<0, 5, 0, 0, 8> table = {
      // header:
      {
          0, 0,  // has_bits_offset, extensions
          111,   // max_field_number
          0,     // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF - (1 << 1) - (1 << 2)   // fields 2, 3
                     - (1 << 3) - (1 << 4),  // fields 4, 5
          offsetof(decltype(table), field_entries),
          5,                        // num_field_entries
          0, 0,                     // num_aux_entries, aux_offset,
          sizeof(decltype(table)),  // sizeof_self
          nullptr,                  // default instance
          nullptr,                  // post_loop_handler
          {},                       // fallback function
      },
      {},  // fast_entries
      // field_lookup_table for 2, 3, 4, 5, 111:
      {{
        111,      0,                  // field 111
        1,                            // 1 skip entry
        0xFFFE,   4,                  // 1 field, entry 4.
        65535, 65535,                 // end of table
      }},
  };
  // clang-format on
  int table_field_numbers[] = {2, 3, 4, 5, 111};

  for (int i : table_field_numbers) {
    EXPECT_THAT(FindFieldEntry(table, i),
                IsEntryForFieldNum(&table, i, table_field_numbers));
  }
  for (int i : {0, 1, 6, 7, 110, 112, 500000000}) {
    ABSL_LOG(WARNING) << "Field " << i;
    EXPECT_THAT(FindFieldEntry(table, i), Eq(nullptr));
  }
}

TEST_F(FindFieldEntryTest, SmallScanRange) {
  // Look up fields past `lookup_table_offset`, but before binary search.
  ASSERT_THAT(small_scan_size(), Eq(4)) << "test needs to be updated";
  // clang-format off
  TcParseTable<0, 6, 0, 0, 8> table = {
      // header:
      {
          0, 0,  // has_bits_offset, extensions
          111,   // max_field_number
          0,     // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF - (1<<0) - (1<<2) - (1<<3) - (1<<4) - (1<<6),  // 1,3-5,7
          offsetof(decltype(table), field_entries),
          6,                        // num_field_entries
          0, 0,                     // num_aux_entries, aux_offset,
          sizeof(decltype(table)),  // sizeof_self
          nullptr,                  // default instance
          nullptr,                  // post_loop_handler
          {},                       // fallback function
      },
      {},  // fast_entries
      // field_lookup_table for 1, 3, 4, 5, 7, 111:
      {{
        111, 0,                                              // field 111
        1,                                                   // 1 skip entry
        0xFFFE, 5,                                           // 1 field, entry 5
        65535, 65535                                         // end of table
      }},
  };
  // clang-format on
  int table_field_numbers[] = {// Sequential entries:
                               1,
                               // Small scan range:
                               3, 4, 5, 7,
                               // Binary search range:
                               111};

  for (int i : table_field_numbers) {
    EXPECT_THAT(FindFieldEntry(table, i),
                IsEntryForFieldNum(&table, i, table_field_numbers));
  }
  for (int i : {0, 2, 6, 8, 9, 110, 112, 500000000}) {
    EXPECT_THAT(FindFieldEntry(table, i), Eq(nullptr));
  }
}

TEST_F(FindFieldEntryTest, BinarySearchRange) {
  // Fields after the sequential and small-scan ranges are looked up using
  // binary search.
  ASSERT_THAT(small_scan_size(), Eq(4)) << "test needs to be updated";

  // clang-format off
  TcParseTable<0, 10, 0, 0, 8> table = {
      // header:
      {
          0, 0,  // has_bits_offset, extensions
          70,    // max_field_number
          0,     // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF - (1<<0) - (1<<2) - (1<<3) - (1<<4)   // 1, 3, 4, 5, 6
                     - (1<<5) - (1<<7) - (1<<8) - (1<<10)  // 8, 9, 11, 12
                     - (1<<11),
          offsetof(decltype(table), field_entries),
          10,                       // num_field_entries
          0, 0,                     // num_aux_entries, aux_offset,
          sizeof(decltype(table)),  // sizeof_self
          nullptr,                  // default instance
          nullptr,                  // post_loop_handler
          {},                       // fallback function
      },
      {},  // fast_entries
      // field_lookup_table for 1, 3, 4, 5, 6, 8, 9, 11, 12, 70
      {{
        70, 0,                                              // field 70
        1,                                                  // 1 skip entry
        0xFFFE, 9,                                          // 1 field, entry 9
        65535, 65535                                        // end of table
      }},
  };
  int table_field_numbers[] = {
        // Sequential entries:
        1,
        // Small scan range:
        3, 4, 5, 6,
        // Binary search range:
        8, 9, 11, 12, 70
  };
  // clang-format on
  for (int i : table_field_numbers) {
    EXPECT_THAT(FindFieldEntry(table, i),
                IsEntryForFieldNum(&table, i, table_field_numbers));
  }
  for (int i : {0, 2, 7, 10, 13, 69, 71, 112, 500000000}) {
    EXPECT_THAT(FindFieldEntry(table, i), Eq(nullptr));
  }
}

TEST_F(FindFieldEntryTest, OutOfRange) {
  // Look up tags that are larger than the maximum in the message.
  TcParseTable<0, 3, 0, 15, 2> table = {
      // header:
      {
          0,  // has_bits_offset
          0,  // extension_offset
          3,  // max_field_number
          0,  // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF - (1 << 0) - (1 << 1) - (1 << 2),  // fields 1, 2, 3
          offsetof(decltype(table), field_entries),
          3,                                       // num_field_entries
          0,                                       // num_aux_entries
          offsetof(decltype(table), field_names),  // no aux_entries
          sizeof(decltype(table)),                 // sizeof_self
          nullptr,                                 // class_data
          nullptr,                                 // post_loop_handler
          {},                                      // fallback function
      },
      {},  // fast_entries
      {{
          // field lookup table
          65535, 65535  // end of table
      }},
      {},  // "mini" table
      {{
          // auxiliary entries (none in this test)
      }},
      {{
          // name lengths
          "\0\1\2\3\0\0\0\0"
          // names
          "1"
          "02"
          "003",
      }},
  };
  int table_field_numbers[] = {1, 2, 3};

  for (int field_num : table_field_numbers) {
    auto* entry = FindFieldEntry(table, field_num);
    EXPECT_THAT(entry,
                IsEntryForFieldNum(&table, field_num, table_field_numbers));

    absl::string_view name = FieldName(table, entry);
    EXPECT_EQ(name, absl::StrFormat("%0*d", field_num, field_num));
  }
  for (int field_num : {0, 4, 112, 500000000}) {
    EXPECT_THAT(FindFieldEntry(table, field_num), Eq(nullptr));
  }
}

TEST_F(FindFieldEntryTest, EmptyMessage) {
  // Ensure that tables with no fields are handled correctly.
  using TableType = TcParseTable<0, 0, 0, 20, 2>;
  TableType table = {
      // header:
      {
          0,  // has_bits_offset
          0,  // extension_offset
          0,  // max_field_number
          0,  // fast_idx_mask,
          offsetof(decltype(table), field_lookup_table),
          0xFFFFFFFF,                              // no fields
          offsetof(decltype(table), field_names),  // no field_entries
          0,                                       // num_field_entries
          0,                                       // num_aux_entries
          offsetof(TableType, field_names),
          sizeof(decltype(table)),  // sizeof_self
          nullptr,                  // default instance
          nullptr,                  // post_loop_handler
          nullptr,                  // fallback function
      },
      {},  // fast_entries
      {{
          // empty field lookup table
          65535,
          65535,
      }},
      {{
          // No field entries
      }},
      {{
          // No aux entries
      }},
      {{
          "\13\0\0\0\0\0\0\0"
          "MessageName",
      }},
  };

  for (int i : {0, 4, 112, 500000000}) {
    EXPECT_THAT(FindFieldEntry(table, i), Eq(nullptr));
  }
  EXPECT_THAT(MessageName(table), Eq("MessageName"));
}

TEST_F(FindFieldEntryTest, SentinelDoesNotReadPastEnd) {
  constexpr uint16_t kLookupOffset = sizeof(TcParseTableBase);
  constexpr uint16_t kSentinel[] = {0xFFFF, 0xFFFF};
  constexpr size_t kByteSize = kLookupOffset + sizeof(kSentinel);

  void* mem =
      AllocateAligned(kByteSize, std::align_val_t{alignof(TcParseTableBase)});
  auto* table = ::new (mem)
      TcParseTableBase(0, 0, 0, 0, kLookupOffset, 0xFFFFFFFFu, kLookupOffset, 0,
                       0, kLookupOffset, kByteSize, nullptr, nullptr, nullptr);
  std::memcpy(table->field_lookup_begin(), kSentinel, sizeof(kSentinel));

  for (uint32_t field_num : {0u, 33u, 0x1FFFFFFFu}) {
    EXPECT_THAT(FindFieldEntry(table, field_num), Eq(nullptr))
        << "field_num=" << field_num;
  }
  SizedAlignedDelete(mem, kByteSize,
                     std::align_val_t{alignof(TcParseTableBase)});

  DynamicMessageFactory factory;
  std::unique_ptr<Message> msg(
      factory.GetPrototype(proto2_unittest::TestEmptyMessage::descriptor())
          ->New());
  EXPECT_FALSE(msg->ParseFromString(absl::string_view("\x00", 1)));
  EXPECT_TRUE(msg->ParseFromString(absl::string_view("\x88\x02\x00", 3)));
}

// Make a monster with lots of field numbers

int32_t test_all_types_table_field_numbers[] = {
    1,   2,   3,   4,   5,   6,   7,   8,   9,   10,   //
    11,  12,  13,  14,  15,  18,  19,  21,  22,  24,   //
    25,  27,  31,  32,  33,  34,  35,  36,  37,  38,   //
    39,  40,  41,  42,  43,  44,  45,  48,  49,  51,   //
    52,  54,  55,  56,  57,  58,  59,  60,  61,  62,   //
    63,  64,  65,  66,  67,  68,  69,  70,  71,  72,   //
    73,  74,  75,  76,  77,  78,  79,  80,  81,  82,   //
    83,  84,  85,  86,  87,  88,  89,  90,  91,  92,   //
    93,  94,  95,  96,  97,  98,  99,  100, 101, 102,  //
    111, 112, 113, 114, 115, 116, 117, 118, 119, 201,  //
    241, 242, 243, 244, 245, 246, 247, 248, 249, 250,  //
    251, 252, 253, 254, 255, 321, 322, 401, 402, 403,  //
    404, 405, 406, 407, 408, 409, 410, 411, 412, 413,  //
    414, 415, 416, 417};

// clang-format off
const TcParseTable<5, 134, 5, 2176, 55> test_all_types_table = {
    // header:
    {
        0, 0,  // has_bits_offset, extensions
        418, 248,    // max_field_number, fast_idx_mask
        offsetof(decltype(test_all_types_table), field_lookup_table),
        977895424,  // skipmap for fields 1-15,18-19,21-22,24-25,27,31-32
        offsetof(decltype(test_all_types_table), field_entries),
        135,         // num_field_entries
        5,           // num_aux_entries
        offsetof(decltype(test_all_types_table), aux_entries),
        sizeof(decltype(test_all_types_table)),  // sizeof_self
        nullptr,                                 // default instance
        nullptr,                                 // post_loop_handler
        nullptr,                                 // fallback function
    },
    {{
        // tail-call table
    }},
    {{  // field lookup table
        //
        // fields 33-417, over 25 skipmap / offset pairs
      33, 0, 25,
      24576,  24,   18,     38,   0,      52,   0,      68,   16320,  84,
      65408,  92,   65535,  99,   65535,  99,   65535,  99,   65535,  99,
      65279,  99,   65535,  100,  65535,  100,  32768,  100,  65535,  115,
      65535,  115,  65535,  115,  65535,  115,  65532,  115,  65535,  117,
      65535,  117,  65535,  117,  65535,  117,  0,      117,  65532,  133,
      // end of table
      65535, 65535
  }},
  {{
      // "mini" table
  }},
  {{  // auxiliary entries (not used in this test)
      {-1, 4},
      {-1, 4},
      {-1, 4},
      {-1, 4},
      {-1, 4},
    }}, {{  // name lengths
      "\1"  // message name
      "\16\16\17\17\17\17\20\20\21\21\16\17\15\17\16\27\30\24\25\25"
      "\15\21\16\16\17\17\17\17\20\20\21\21\16\17\15\17\16\27\30\24"
      "\25\25\15\17\17\21\21\21\21\23\23\25\25\17\20\15\21\20\31\32"
      "\26\27\14\14\15\15\15\15\16\16\17\17\14\15\13\22\16\16\17\17"
      "\17\17\20\20\21\21\16\17\15\24\14\24\14\13\12\14\13\14\12\4"
      "\15\15\16\16\16\16\17\17\20\20\15\16\14\16\15\25\25\12\13\14"
      "\15\13\15\12\12\13\14\14\14\16\16\15\15\16\0"
        // names
      "M"
      "optional_int32"
      "optional_int64"
      "optional_uint32"
      "optional_uint64"
      "optional_sint32"
      "optional_sint64"
      "optional_fixed32"
      "optional_fixed64"
      "optional_sfixed32"
      "optional_sfixed64"
      "optional_float"
      "optional_double"
      "optional_bool"
      "optional_string"
      "optional_bytes"
      "optional_nested_message"
      "optional_foreign_message"
      "optional_nested_enum"
      "optional_foreign_enum"
      "optional_string_piece"
      "optional_cord"
      "recursive_message"
      "repeated_int32"
      "repeated_int64"
      "repeated_uint32"
      "repeated_uint64"
      "repeated_sint32"
      "repeated_sint64"
      "repeated_fixed32"
      "repeated_fixed64"
      "repeated_sfixed32"
      "repeated_sfixed64"
      "repeated_float"
      "repeated_double"
      "repeated_bool"
      "repeated_string"
      "repeated_bytes"
      "repeated_nested_message"
      "repeated_foreign_message"
      "repeated_nested_enum"
      "repeated_foreign_enum"
      "repeated_string_piece"
      "repeated_cord"
      "map_int32_int32"
      "map_int64_int64"
      "map_uint32_uint32"
      "map_uint64_uint64"
      "map_sint32_sint32"
      "map_sint64_sint64"
      "map_fixed32_fixed32"
      "map_fixed64_fixed64"
      "map_sfixed32_sfixed32"
      "map_sfixed64_sfixed64"
      "map_int32_float"
      "map_int32_double"
      "map_bool_bool"
      "map_string_string"
      "map_string_bytes"
      "map_string_nested_message"
      "map_string_foreign_message"
      "map_string_nested_enum"
      "map_string_foreign_enum"
      "packed_int32"
      "packed_int64"
      "packed_uint32"
      "packed_uint64"
      "packed_sint32"
      "packed_sint64"
      "packed_fixed32"
      "packed_fixed64"
      "packed_sfixed32"
      "packed_sfixed64"
      "packed_float"
      "packed_double"
      "packed_bool"
      "packed_nested_enum"
      "unpacked_int32"
      "unpacked_int64"
      "unpacked_uint32"
      "unpacked_uint64"
      "unpacked_sint32"
      "unpacked_sint64"
      "unpacked_fixed32"
      "unpacked_fixed64"
      "unpacked_sfixed32"
      "unpacked_sfixed64"
      "unpacked_float"
      "unpacked_double"
      "unpacked_bool"
      "unpacked_nested_enum"
      "oneof_uint32"
      "oneof_nested_message"
      "oneof_string"
      "oneof_bytes"
      "oneof_bool"
      "oneof_uint64"
      "oneof_float"
      "oneof_double"
      "oneof_enum"
      "data"
      "default_int32"
      "default_int64"
      "default_uint32"
      "default_uint64"
      "default_sint32"
      "default_sint64"
      "default_fixed32"
      "default_fixed64"
      "default_sfixed32"
      "default_sfixed64"
      "default_float"
      "default_double"
      "default_bool"
      "default_string"
      "default_bytes"
      "optional_lazy_message"
      "repeated_lazy_message"
      "fieldname1"
      "field_name2"
      "_field_name3"
      "field__name4_"
      "field0name5"
      "field_0_name6"
      "fieldName7"
      "FieldName8"
      "field_Name9"
      "Field_Name10"
      "FIELD_NAME11"
      "FIELD_name12"
      "__field_name13"
      "__Field_name14"
      "field__name15"
      "field__Name16"
      "field_name17__"
  }},
};
// clang-format on

TEST_F(FindFieldEntryTest, BigMessage) {
  EXPECT_THAT(MessageName(test_all_types_table), Eq("M"));
  for (int field_num :
       {1, 12, 31, 42, 57, 68, 79, 90, 101, 119, 249, 402, 412}) {
    auto* entry = FindFieldEntry(test_all_types_table, field_num);
    absl::string_view name = FieldName(test_all_types_table, entry);
    switch (field_num) {
      case 1:
        EXPECT_THAT(name, Eq("optional_int32"));
        break;
      case 12:
        EXPECT_THAT(name, Eq("optional_double"));
        break;
      case 31:
        EXPECT_THAT(name, Eq("repeated_int32"));
        break;
      case 42:
        EXPECT_THAT(name, Eq("repeated_double"));
        break;
      case 57:
        EXPECT_THAT(name, Eq("map_int64_int64"));
        break;
      case 68:
        EXPECT_THAT(name, Eq("map_bool_bool"));
        break;
      case 79:
        EXPECT_THAT(name, Eq("packed_sint32"));
        break;
      case 90:
        EXPECT_THAT(name, Eq("unpacked_int64"));
        break;
      case 101:
        EXPECT_THAT(name, Eq("unpacked_bool"));
        break;
      case 119:
        EXPECT_THAT(name, Eq("oneof_enum"));
        break;
      case 249:
        EXPECT_THAT(name, Eq("default_sfixed32"));
        break;
      case 402:
        EXPECT_THAT(name, Eq("field_name2"));
        break;
      case 412:
        EXPECT_THAT(name, Eq("FIELD_name12"));
        break;
    }
  }
}

TEST(GeneratedMessageTctableLiteTest, PackedEnumSmallRange) {
  // RepeatedField::Reserve(n) may set the capacity to something greater than n,
  // and this "upgrade" algorithm can even be different depending on compiler
  // optimizations!  This value is chosen such that -- with the current
  // implementation of Reserve() -- Reserve(kNumVals) always results in a
  // different final capacity than you'd get by adding elements one at a time.
  constexpr int kNumVals = 1023;
  proto2_unittest::TestPackedEnumSmallRange proto;
  for (int i = 0; i < kNumVals; i++) {
    proto.add_vals(proto2_unittest::TestPackedEnumSmallRange::FOO);
  }

  proto2_unittest::TestPackedEnumSmallRange new_proto;
  ABSL_CHECK(new_proto.ParseFromString(proto.SerializeAsString()));

  // We should have reserved exactly the right size for new_proto's `vals`,
  // rather than growing it on demand like we did in `proto`.
  EXPECT_LT(new_proto.vals().Capacity(), proto.vals().Capacity());

  // Check that new_proto's capacity is equal to exactly what we'd get from
  // calling Reserve(n).
  proto2_unittest::TestPackedEnumSmallRange empty_proto;
  empty_proto.mutable_vals()->Reserve(kNumVals);
  EXPECT_EQ(new_proto.vals().Capacity(), empty_proto.vals().Capacity());
}

// Create a serialized proto which falsely claims to have a packed array of
// enums of length a little less than 2^31.  We merge this with a proto that
// already has a few elements in this array.
//
// This test checks that the parser doesn't overflow an int32 when computing the
// array's new length.
TEST(GeneratedMessageTctableLiteTest, PackedEnumSmallRangeLargeSize) {
  if constexpr (internal::HasAnySanitizer()) {
    GTEST_SKIP() << "This test attempts to allocate 8GB of memory, which OOMs "
                    "in sanitizer mode.";
  }

#ifdef _WIN32
  // This test OOMs on Windows.  I think this is because Windows is committing
  // the entirety of the 8GB malloc'ed range, whereas Linux maps it but doesn't
  // commit it.
  return;
#endif

  // This test is only meaningful on 64-bit platforms.  On 32-bit platforms, we
  // can't allocate 2^31 4-byte elements anyway; that is a straightforward OOM.
  if (sizeof(size_t) < 8) {
    return;
  }

  // Create a serialized proto that contains just `field 1: length ~2^31`.  We
  // don't put the actual data in there, just the field header.
  uint8_t serialize_buffer[64];
  uint8_t* serialize_ptr = serialize_buffer;
  serialize_ptr = WireFormatLite::WriteTagToArray(
      1, WireFormatLite::WIRETYPE_LENGTH_DELIMITED, serialize_ptr);
  // INT32_MAX is not a valid array length because RepeatedField uses a bit of
  // space for its metadata.  We can be a little short of it, that's fine.
  serialize_ptr = WireFormatLite::WriteUInt32NoTagToArray(
      std::numeric_limits<int32_t>::max() - 64, serialize_ptr);

  absl::string_view serialized{
      reinterpret_cast<char*>(&serialize_buffer[0]),
      static_cast<size_t>(serialize_ptr - serialize_buffer)};

  // This isn't a legal proto because the given array length (a little less than
  // 2^31) doesn't match the actual array length (0).  But all we're checking
  // for here is that we don't have UB when deserializing.
  proto2_unittest::TestPackedEnumSmallRange proto;
  // Add a few elements to the proto so that when we MergeFromString, the final
  // array length is greater than INT32_MAX.
  for (int i = 0; i < 128; i++) {
    proto.add_vals(proto2_unittest::TestPackedEnumSmallRange::FOO);
  }
  EXPECT_FALSE(proto.MergeFromString(serialized));
}

TEST(GeneratedMessageTctableLiteTest, UnpackedRepeatedVarintAllLengths) {
  // Off the arena, the parser counts the elements of an unpacked repeated
  // varint field before reserving. Cover every encoded length from 1 to 10
  // bytes (including negative int32/int64), in an order where adjacent lengths
  // differ.
  std::vector<uint64_t> values;
  for (int round = 0; round < 3; ++round) {
    for (int len = 1; len <= 10; ++len) {
      const int shifted = (len * (round + 3)) % 10 + 1;
      values.push_back(uint64_t{1} << (7 * (shifted - 1)));
    }
  }
  values.push_back(static_cast<uint64_t>(int64_t{-1}));
  values.push_back(static_cast<uint64_t>(int64_t{-123456789}));

  proto2_unittest::TestUnpackedTypes source;
  for (uint64_t v : values) {
    source.add_unpacked_uint64(v);
    source.add_unpacked_int64(static_cast<int64_t>(v));
    source.add_unpacked_sint64(static_cast<int64_t>(v - 1));
    source.add_unpacked_int32(static_cast<int32_t>(v));
  }
  const std::string serialized = source.SerializeAsString();

  proto2_unittest::TestUnpackedTypes parsed;
  ASSERT_TRUE(parsed.ParseFromString(serialized));
  EXPECT_THAT(parsed.unpacked_uint64(),
              ElementsAreArray(source.unpacked_uint64()));
  EXPECT_THAT(parsed.unpacked_int64(),
              ElementsAreArray(source.unpacked_int64()));
  EXPECT_THAT(parsed.unpacked_sint64(),
              ElementsAreArray(source.unpacked_sint64()));
  EXPECT_THAT(parsed.unpacked_int32(),
              ElementsAreArray(source.unpacked_int32()));
  EXPECT_EQ(parsed.SerializeAsString(), serialized);

  // Also test chunked ArrayInputStream parsing across buffer boundaries.
  for (int block_size : {1, 3, 7, 16}) {
    SCOPED_TRACE(absl::StrCat("block_size=", block_size));
    io::ArrayInputStream input(serialized.data(),
                               static_cast<int>(serialized.size()), block_size);
    proto2_unittest::TestUnpackedTypes chunked;
    ASSERT_TRUE(chunked.ParseFromZeroCopyStream(&input));
    EXPECT_THAT(chunked.unpacked_uint64(),
                ElementsAreArray(source.unpacked_uint64()));
    EXPECT_THAT(chunked.unpacked_int64(),
                ElementsAreArray(source.unpacked_int64()));
  }

  // Test 1-byte tag (FastV64R1, field number 1) via DynamicMessage so both
  // 1-byte and 2-byte TagType instantiations of RepeatedVarint are covered.
  FileDescriptorProto fdp;
  fdp.set_name("unpacked_r1.proto");
  fdp.set_syntax("proto2");
  DescriptorProto* md = fdp.add_message_type();
  md->set_name("U1");
  FieldDescriptorProto* fd = md->add_field();
  fd->set_name("u64");
  fd->set_number(1);
  fd->set_label(FieldDescriptorProto::LABEL_REPEATED);
  fd->set_type(FieldDescriptorProto::TYPE_UINT64);
  DescriptorPool pool;
  const FileDescriptor* file_desc = pool.BuildFile(fdp);
  ASSERT_NE(file_desc, nullptr);
  const Descriptor* desc = file_desc->FindMessageTypeByName("U1");
  DynamicMessageFactory factory(&pool);
  std::unique_ptr<Message> dyn_src(factory.GetPrototype(desc)->New());
  const Reflection* refl = dyn_src->GetReflection();
  for (uint64_t v : values) refl->AddUInt64(dyn_src.get(), desc->field(0), v);
  const std::string dyn_wire = dyn_src->SerializeAsString();
  for (int block_size : {-1, 1, 7, 16}) {
    std::unique_ptr<Message> dyn_parsed(factory.GetPrototype(desc)->New());
    if (block_size < 0) {
      ASSERT_TRUE(dyn_parsed->ParseFromString(dyn_wire));
    } else {
      io::ArrayInputStream in(dyn_wire.data(),
                              static_cast<int>(dyn_wire.size()), block_size);
      ASSERT_TRUE(dyn_parsed->ParseFromZeroCopyStream(&in));
    }
    ASSERT_EQ(refl->FieldSize(*dyn_parsed, desc->field(0)),
              static_cast<int>(values.size()));
    for (size_t i = 0; i < values.size(); ++i) {
      EXPECT_EQ(refl->GetRepeatedUInt64(*dyn_parsed, desc->field(0), i),
                values[i]);
    }
  }
}

TEST(GeneratedMessageTctableLiteTest, UnpackedRepeatedVarintOverlong) {
  uint8_t tag_buf[8];
  uint8_t* tag_end = WireFormatLite::WriteTagToArray(
      proto2_unittest::TestUnpackedTypes::kUnpackedUint64FieldNumber,
      WireFormatLite::WIRETYPE_VARINT, tag_buf);
  const std::string field_tag(reinterpret_cast<char*>(tag_buf),
                              tag_end - tag_buf);
  const std::string one = absl::StrCat(field_tag, "\x01");
  // Trailing valid elements push `eleven_bytes` well before `limit_end_`.
  std::string trailing;
  for (int i = 0; i < 16; ++i) trailing += one;

  // A 10-byte non-canonical encoding of zero is valid.
  const std::string ten_bytes =
      absl::StrCat(field_tag, std::string(9, '\x80'), std::string(1, '\0'));
  proto2_unittest::TestUnpackedTypes parsed;
  ASSERT_TRUE(parsed.ParseFromString(absl::StrCat(one, ten_bytes, one)));
  EXPECT_THAT(parsed.unpacked_uint64(), ElementsAreArray<uint64_t>({1, 0, 1}));

  // An 11-byte varint is malformed, at EOF and mid-buffer.
  const std::string eleven_bytes =
      absl::StrCat(field_tag, std::string(10, '\x80'), std::string(1, '\0'));
  EXPECT_FALSE(parsed.ParseFromString(absl::StrCat(one, eleven_bytes)));
  EXPECT_FALSE(
      parsed.ParseFromString(absl::StrCat(one, eleven_bytes, trailing)));
  EXPECT_FALSE(parsed.ParseFromString(
      absl::StrCat(one, field_tag, std::string(40, '\x80'), trailing)));

  // A varint truncated by the end of input is malformed.
  EXPECT_FALSE(parsed.ParseFromString(
      absl::StrCat(one, field_tag, std::string(5, '\x80'))));
}

TEST(GeneratedMessageTctableLiteTest, Utf8ValidationAllLengthsAndPositions) {
  // proto3 message with a singular string, a repeated string and a
  // map<string, string>, all of which are UTF-8 validated during parsing.
  FileDescriptorProto file_proto;
  file_proto.set_name("utf8_test.proto");
  file_proto.set_syntax("proto3");
  DescriptorProto* message_proto = file_proto.add_message_type();
  message_proto->set_name("M");
  DescriptorProto* entry_proto = message_proto->add_nested_type();
  entry_proto->set_name("MEntry");
  entry_proto->mutable_options()->set_map_entry(true);
  for (int i = 1; i <= 2; ++i) {
    FieldDescriptorProto* field = entry_proto->add_field();
    field->set_name(i == 1 ? "key" : "value");
    field->set_number(i);
    field->set_label(FieldDescriptorProto::LABEL_OPTIONAL);
    field->set_type(FieldDescriptorProto::TYPE_STRING);
  }
  for (int i = 1; i <= 3; ++i) {
    FieldDescriptorProto* field = message_proto->add_field();
    field->set_name(i == 3 ? "m" : absl::StrCat("f", i));
    field->set_number(i);
    field->set_label(i == 1 ? FieldDescriptorProto::LABEL_OPTIONAL
                            : FieldDescriptorProto::LABEL_REPEATED);
    if (i == 3) {
      field->set_type(FieldDescriptorProto::TYPE_MESSAGE);
      field->set_type_name(".M.MEntry");
    } else {
      field->set_type(FieldDescriptorProto::TYPE_STRING);
    }
  }
  DescriptorPool pool;
  const FileDescriptor* file_desc = pool.BuildFile(file_proto);
  ASSERT_NE(file_desc, nullptr);
  const Descriptor* desc = file_desc->FindMessageTypeByName("M");
  ASSERT_NE(desc, nullptr);
  DynamicMessageFactory factory(&pool);
  const Message* prototype = factory.GetPrototype(desc);

  auto length_delimited = [](int field_number, absl::string_view payload) {
    std::string out(
        1, static_cast<char>(WireFormatLite::MakeTag(
               field_number, WireFormatLite::WIRETYPE_LENGTH_DELIMITED)));
    for (uint32_t n = payload.size(); true; n >>= 7) {
      out.push_back(static_cast<char>((n & 0x7F) | (n >= 0x80 ? 0x80 : 0)));
      if (n < 0x80) break;
    }
    absl::StrAppend(&out, payload);
    return out;
  };
  auto encode = [&](absl::string_view s) {
    return std::vector<std::string>{
        length_delimited(1, s),
        absl::StrCat(length_delimited(2, "x"), length_delimited(2, s),
                     length_delimited(2, "y")),
        length_delimited(
            3, absl::StrCat(length_delimited(1, s), length_delimited(2, "v"))),
        length_delimited(
            3, absl::StrCat(length_delimited(1, "k"), length_delimited(2, s))),
    };
  };
  auto parses = [&](const std::string& wire, Arena* arena) {
    Message* msg = prototype->New(arena);
    bool ok = msg->ParseFromString(wire);
    if (arena == nullptr) delete msg;
    return ok;
  };

  // Cover all valid ASCII & multi-byte UTF-8 lengths 0..80.
  for (int size = 0; size <= 80; ++size) {
    SCOPED_TRACE(absl::StrCat("size ", size));
    const std::string ascii(size, 'a');
    for (const std::string& wire : encode(ascii)) {
      Arena arena;
      EXPECT_TRUE(parses(wire, nullptr));
      EXPECT_TRUE(parses(wire, &arena));
    }
    std::unique_ptr<Message> msg(prototype->New());
    ASSERT_TRUE(msg->ParseFromString(encode(ascii)[0] + encode(ascii)[1]));
    const Reflection* reflection = msg->GetReflection();
    EXPECT_EQ(reflection->GetString(*msg, desc->field(0)), ascii);
    EXPECT_EQ(reflection->GetRepeatedString(*msg, desc->field(1), 1), ascii);
    if (size >= 3) {
      for (int pos : {0, (size - 3) / 2, size - 3}) {
        std::string valid = ascii;
        valid.replace(pos, 3, "\xE6\x97\xA5");
        EXPECT_TRUE(parses(encode(valid)[0], nullptr));
      }
    }
  }

  // Test invalid high bytes at every position across all branch-boundary sizes
  // (1..3, 4..7, 8, 9..16, 17..64, >64) without excessive ERROR log spam.
  for (int size : {1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 63, 64, 65}) {
    SCOPED_TRACE(absl::StrCat("invalid_size ", size));
    const std::string ascii(size, 'a');
    for (int pos = 0; pos < size; ++pos) {
      std::string invalid = ascii;
      invalid[pos] = '\xFF';
      EXPECT_FALSE(parses(encode(invalid)[0], nullptr));
      if (pos == 0 || pos == size - 1) {
        Arena arena;
        for (const std::string& wire : encode(invalid)) {
          EXPECT_FALSE(parses(wire, nullptr));
          EXPECT_FALSE(parses(wire, &arena));
        }
      }
    }
  }

  // Surrogate, overlong, truncated, and > U+10FFFF sequences must be rejected.
  for (absl::string_view bad :
       {"\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xED\xBF\xBF",
        "\xF0\x80\x80\x80", "\xF4\x90\x80\x80", "\xC3"}) {
    for (int pad : {0, 8, 24, 60}) {
      std::string s = absl::StrCat(std::string(pad, 'a'), bad);
      for (const std::string& wire : encode(s)) {
        EXPECT_FALSE(parses(wire, nullptr));
      }
    }
  }
}

TEST(GeneratedMessageTctableLiteTest, HeapSingularStringDirectConstruct) {
  proto2_unittest::TestAllTypes source;
  source.set_optional_string("hello_direct_construct");
  source.set_default_string("");
  source.set_oneof_string("oneof_miniparse_direct_construct_value");
  const std::string wire = source.SerializeAsString();

  // Contiguous heap parse, chunked non-contiguous ZCIS parse, and repeated
  // overwrites of an already-populated singular string field.
  for (int block_size : {-1, 1, 5, 16, 64}) {
    SCOPED_TRACE(absl::StrCat("block_size=", block_size));
    proto2_unittest::TestAllTypes parsed;
    if (block_size < 0) {
      ASSERT_TRUE(parsed.ParseFromString(wire));
    } else {
      io::ArrayInputStream input(wire.data(), static_cast<int>(wire.size()),
                                 block_size);
      ASSERT_TRUE(parsed.ParseFromZeroCopyStream(&input));
    }
    EXPECT_TRUE(parsed.has_optional_string());
    EXPECT_EQ(parsed.optional_string(), "hello_direct_construct");
    EXPECT_TRUE(parsed.has_default_string());
    EXPECT_EQ(parsed.default_string(), "");
    EXPECT_EQ(parsed.oneof_string(), "oneof_miniparse_direct_construct_value");

    // Merging a second copy exercises the non-default overwrite branch.
    ASSERT_TRUE(parsed.MergeFromString(wire));
    EXPECT_EQ(parsed.optional_string(), "hello_direct_construct");
    EXPECT_EQ(parsed.oneof_string(), "oneof_miniparse_direct_construct_value");
  }

  // Empty string sets presence cleanly on a default heap field.
  proto2_unittest::TestAllTypes empty_str_src;
  empty_str_src.set_optional_string("");
  proto2_unittest::TestAllTypes empty_str_parsed;
  ASSERT_TRUE(
      empty_str_parsed.ParseFromString(empty_str_src.SerializeAsString()));
  EXPECT_TRUE(empty_str_parsed.has_optional_string());
  EXPECT_EQ(empty_str_parsed.optional_string(), "");

  // Switching active oneof member from uint32 to string during MergeFromString.
  proto2_unittest::TestAllTypes oneof_msg;
  oneof_msg.set_oneof_uint32(12345);
  proto2_unittest::TestAllTypes oneof_str_src;
  oneof_str_src.set_oneof_string("switched_to_string");
  ASSERT_TRUE(oneof_msg.MergeFromString(oneof_str_src.SerializeAsString()));
  EXPECT_TRUE(oneof_msg.has_oneof_string());
  EXPECT_EQ(oneof_msg.oneof_string(), "switched_to_string");

  // Submessage pushed-limit overrun: inner string claims length 14 inside a
  // 6-byte submessage (within kSlopBytes of limit_end_) with trailing outer
  // bytes. Must fail cleanly without leaking or corrupting the message.
  {
    // TestAllTypes::optional_nested_message is field 18 (tag 0x92 0x01);
    // NestedMessage has no string, so use optional_foreign_message or dynamic
    // wrapper with nested string field 14 (optional_string: tag 0x72).
    // optional_lazy_message / optional_nested_message: use TestAllTypes
    // recursive optional_optional_nested? Even simpler: TestAllTypes field 14
    // inside a length-delimited TestAllTypes (parse via MergeFromString on
    // length-delimited field 14 with truncated/invalid varint length).
    std::string bad_len = "\x72" + std::string(11, '\x80');
    proto2_unittest::TestAllTypes err_msg;
    EXPECT_FALSE(err_msg.ParseFromString(bad_len));
    // Message must remain safely destructible / readable after error.
    EXPECT_EQ(err_msg.optional_string(), "");

    // Submessage limit overrun on a dynamic outer/inner proto with string.
    FileDescriptorProto fdp;
    fdp.set_name("limit_overrun.proto");
    fdp.set_syntax("proto2");
    DescriptorProto* inner = fdp.add_message_type();
    inner->set_name("Inner");
    FieldDescriptorProto* sf = inner->add_field();
    sf->set_name("s");
    sf->set_number(1);
    sf->set_label(FieldDescriptorProto::LABEL_OPTIONAL);
    sf->set_type(FieldDescriptorProto::TYPE_STRING);
    DescriptorProto* outer = fdp.add_message_type();
    outer->set_name("Outer");
    FieldDescriptorProto* sub = outer->add_field();
    sub->set_name("sub");
    sub->set_number(1);
    sub->set_label(FieldDescriptorProto::LABEL_OPTIONAL);
    sub->set_type(FieldDescriptorProto::TYPE_MESSAGE);
    sub->set_type_name(".Inner");
    FieldDescriptorProto* tail = outer->add_field();
    tail->set_name("tail");
    tail->set_number(2);
    tail->set_label(FieldDescriptorProto::LABEL_OPTIONAL);
    tail->set_type(FieldDescriptorProto::TYPE_STRING);
    DescriptorPool pool;
    const FileDescriptor* file_desc = pool.BuildFile(fdp);
    ASSERT_NE(file_desc, nullptr);
    DynamicMessageFactory factory(&pool);
    std::unique_ptr<Message> out_msg(
        factory.GetPrototype(file_desc->FindMessageTypeByName("Outer"))->New());
    // sub has len=6, inner string s declares len=14 (overruns sub by 10B,
    // inside kSlopBytes=16), followed by 24 bytes of trailing outer field.
    std::string wire = std::string("\x0a\x06\x0a\x0e", 4) + "abcd" +
                       std::string("\x12\x18", 2) + std::string(24, 'z');
    EXPECT_FALSE(out_msg->ParseFromString(wire));
  }
}

TEST(GeneratedMessageTctableLiteTest,
     PackedEnumSmallRangeSizeLargerThanInputSize) {
  // Create a serialized proto that contains just `field 1: length 2^20`.  We
  // don't put the actual data in there, just the field header.
  uint8_t serialize_buffer[64];
  uint8_t* serialize_ptr = serialize_buffer;
  serialize_ptr = WireFormatLite::WriteTagToArray(
      1, WireFormatLite::WIRETYPE_LENGTH_DELIMITED, serialize_ptr);
  serialize_ptr =
      WireFormatLite::WriteUInt32NoTagToArray(uint32_t{1} << 20, serialize_ptr);

  absl::string_view serialized{
      reinterpret_cast<char*>(&serialize_buffer[0]),
      static_cast<size_t>(serialize_ptr - serialize_buffer)};

  // The deserialized proto should reserve much less than 2^20 elements for
  // field 1, because it notices that the input serialized proto is much smaller
  // than 2^20 bytes.
  proto2_unittest::TestPackedEnumSmallRange proto;
  // TODO: Remove this suppression.
  (void)proto.MergeFromString(serialized);
  EXPECT_LE(proto.vals().Capacity(), 2048);
}

TEST(GeneratedMessageTctableLiteTest, RepeatedStringTrimmedOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  // RepeatedPtrField allocates power-of-two byte sizes for its backing storage:
  // Rep header (8 bytes) + sizeof(void*) * capacity.
  // Power-of-two allocations (16B, 32B, 64B, ...) correspond to capacities of
  // 1, 3, 7, 15, ... elements (i.e. (2^N - 8) / 8 = 2^(N-3) - 1).
  // We choose 5 elements because it falls strictly between capacity boundaries
  // 3 and 7: parsing 5 elements requires a 64-byte allocation with capacity 7,
  // leaving 2 unused element slots. Without trimming (on heap or if fast parser
  // does not trim), capacity remains 7 (> 5). When trimmed on arena, the unused
  // tail space is returned in place, trimming capacity down to exactly 5.
  proto2_unittest::RepeatedStringTrim source;
  for (int i = 0; i < 5; ++i) {
    source.add_fast_string(absl::StrCat("fast_str_", i));
    source.add_fast_bytes(absl::StrCat("fast_bytes_", i));
    source.add_mini_string(absl::StrCat("mini_str_", i));
    source.add_mini_bytes(absl::StrCat("mini_bytes_", i));
  }
  const std::string serialized = source.SerializeAsString();

  // On the heap (no arena), capacity is not trimmed.
  proto2_unittest::RepeatedStringTrim heap_proto;
  ASSERT_TRUE(heap_proto.ParseFromString(serialized));
  EXPECT_EQ(heap_proto.fast_string().Capacity(), 7);
  EXPECT_EQ(heap_proto.fast_bytes().Capacity(), 7);
  EXPECT_EQ(heap_proto.mini_string().Capacity(), 7);
  EXPECT_EQ(heap_proto.mini_bytes().Capacity(), 7);

  // On an arena, capacity is trimmed down to the number of elements.
  Arena arena;
  auto* arena_proto =
      Arena::Create<proto2_unittest::RepeatedStringTrim>(&arena);
  ASSERT_TRUE(arena_proto->ParseFromString(serialized));
  EXPECT_EQ(arena_proto->fast_string().Capacity(), 5);
  EXPECT_EQ(arena_proto->fast_bytes().Capacity(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
  EXPECT_EQ(arena_proto->mini_bytes().Capacity(), 5);
}

// We use this input stream as a way to inspect the state of the system during
// parsing. We can inject a callback on every byte read from the input stream.
class IntrusiveTestZeroCopyInputStream : public io::ZeroCopyInputStream {
 public:
  IntrusiveTestZeroCopyInputStream(std::string str,
                                   absl::AnyInvocable<void()> on_next)
      : str_(std::move(str)), on_next_(std::move(on_next)) {}

  bool Next(const void** buf, int* size) override {
    on_next_();
    if (pos_ >= str_.size()) return false;
    *buf = str_.data() + pos_;
    *size = 1;
    ++pos_;
    return true;
  }

  void BackUp(int count) override { pos_ -= count; }

  bool Skip(int n) override {
    if (str_.size() - pos_ < n) {
      return false;
    }
    pos_ += n;
    return true;
  }

  int64_t ByteCount() const override { return pos_; }

 private:
  std::string str_;
  size_t pos_ = 0;
  absl::AnyInvocable<void()> on_next_;
};

TEST(GeneratedMessageTctableLiteTest,
     RepeatedStringTrimmedOnArenaFragmentedInput) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  proto2_unittest::RepeatedStringTrim source;
  for (int i = 0; i < 5; ++i) {
    source.add_fast_string(absl::StrCat("fast_str_", i));
    source.add_mini_string(absl::StrCat("mini_str_", i));
  }

  Arena arena;
  auto* arena_proto =
      Arena::Create<proto2_unittest::RepeatedStringTrim>(&arena);

  auto* fast_string = arena_proto->mutable_fast_string();
  auto* mini_string = arena_proto->mutable_mini_string();

  // We use an intrusive input stream to verify the repeated field at every step
  // of the way.
  // We want to make sure the capacity is not shrunk prematurely. If it is, it
  // means we didn't loop in the parser until we saw the whole input for the
  // field.
  IntrusiveTestZeroCopyInputStream stream(source.SerializeAsString(), [&] {
    // They have to be 2^n-1, or `5` because that is the final one.
    EXPECT_THAT(fast_string->Capacity(), AnyOf(1, 3, 5, 7));
    EXPECT_THAT(mini_string->Capacity(), AnyOf(1, 3, 5, 7));
  });

  // On an arena, capacity is trimmed down to the number of elements.
  ASSERT_TRUE(arena_proto->ParseFromZeroCopyStream(&stream));
  EXPECT_EQ(arena_proto->fast_string().Capacity(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedStringTrimmedDiscontiguousChunksOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  Arena arena;
  auto* arena_proto =
      Arena::Create<proto2_unittest::RepeatedStringTrim>(&arena);

  // Serialize fields out of order so that mini_string arrives in two chunks.
  // Chunk 1 has 5 elements, which requires a 64-byte allocation (capacity 7)
  // and is trimmed down to 5 elements (48 bytes, a non-power-of-two size).
  // Chunk 2 has a single int, so no allocations needed. Because no arena
  // allocation occurred for chunk 2, chunk 1's non-power-of-two allocation
  // remains at the tail of the arena. When chunk 3 arrives, TryGrowTail
  // succeeds in growing chunk 1's allocation in place, which is then trimmed to
  // the final size (6 elements).

  proto2_unittest::RepeatedStringTrim chunk1;
  for (int i = 0; i < 5; ++i) {
    chunk1.add_mini_string(absl::StrCat("str_", i));
  }
  ASSERT_TRUE(arena_proto->ParseFromString(chunk1.SerializeAsString()));

  EXPECT_EQ(arena_proto->mini_string().size(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(arena_proto->mini_string(i), absl::StrCat("str_", i));
  }
  const void* buf = arena_proto->mini_string().data();

  proto2_unittest::RepeatedStringTrim chunk2;
  chunk2.set_i32(7);
  proto2_unittest::RepeatedStringTrim chunk3;
  chunk3.add_mini_string("str_5");
  ASSERT_TRUE(arena_proto->MergeFromString(
      absl::StrCat(chunk2.SerializeAsString(), chunk3.SerializeAsString())));

  // Verify that we grew in place.
  EXPECT_EQ(buf, arena_proto->mini_string().data());

  EXPECT_EQ(arena_proto->i32(), 7);
  EXPECT_EQ(arena_proto->mini_string().size(), 6);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 6);
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(arena_proto->mini_string(i), absl::StrCat("str_", i));
  }
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedStringTrimmedDiscontiguousChunksWithInterveningAllocationOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  Arena arena;
  auto* arena_proto =
      Arena::Create<proto2_unittest::RepeatedStringTrim>(&arena);

  proto2_unittest::RepeatedStringTrim chunk1;
  for (int i = 0; i < 5; ++i) {
    chunk1.add_mini_string(absl::StrCat("str_", i));
  }
  ASSERT_TRUE(arena_proto->ParseFromString(chunk1.SerializeAsString()));

  EXPECT_EQ(arena_proto->mini_string().size(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(arena_proto->mini_string(i), absl::StrCat("str_", i));
  }
  const void* buf = arena_proto->mini_string().data();

  // Chunk 1 parses 5 elements for mini_string, which trims down to 5 elements
  // (48 bytes, non-power-of-two).
  // Chunk 2 parses a message field, which causes an allocation on the arena.
  // When chunk 3 arrives with another mini_string element, chunk 1's allocation
  // is no longer at the arena tail, so TryGrowTail fails. mini_string must
  // allocate a new buffer on the arena, copy the previous elements, and then
  // trim the new buffer at the tail down to 6 elements.
  proto2_unittest::RepeatedStringTrim chunk2;
  chunk2.mutable_msg()->set_i32(7);
  proto2_unittest::RepeatedStringTrim chunk3;
  chunk3.add_mini_string("str_5");
  ASSERT_TRUE(arena_proto->MergeFromString(
      absl::StrCat(chunk2.SerializeAsString(), chunk3.SerializeAsString())));

  // Verify that it had to reallocate.
  EXPECT_NE(buf, arena_proto->mini_string().data());

  EXPECT_TRUE(arena_proto->has_msg());
  EXPECT_EQ(arena_proto->mini_string().size(), 6);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 6);
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(arena_proto->mini_string(i), absl::StrCat("str_", i));
  }
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedStringTrimmedReusedMessageOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  Arena arena;
  auto* arena_proto =
      Arena::Create<proto2_unittest::RepeatedStringTrim>(&arena);

  // Add 5 elements without parsing so that allocated_size is 5 and capacity is
  // 7 (at the tail of the arena).
  for (int i = 0; i < 5; ++i) {
    arena_proto->add_mini_string(absl::StrCat("init_", i));
  }
  EXPECT_EQ(arena_proto->mini_string().size(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 7);

  // Now reuse the message via ParseFromString (which calls Clear(), setting
  // size to 0 while keeping allocated_size at 5). Parse only 2 elements into
  // mini_string, followed by a submessage `msg` that allocates on the arena.
  // TryShrinkToFit must trim capacity from 7 down to allocated_size (5), NOT
  // down to size (2). If it trimmed to size (2), the 3 cleared std::string*
  // slots would be returned to the arena, overwritten by `msg`, and then
  // reused on the next parse.
  proto2_unittest::RepeatedStringTrim small_strings;
  for (int i = 0; i < 2; ++i) {
    small_strings.add_mini_string(absl::StrCat("small_", i));
  }
  proto2_unittest::RepeatedStringTrim small_msg;
  small_msg.mutable_msg()->set_i32(7);
  ASSERT_TRUE(arena_proto->ParseFromString(absl::StrCat(
      small_strings.SerializeAsString(), small_msg.SerializeAsString())));

  EXPECT_EQ(arena_proto->mini_string().size(), 2);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
  EXPECT_EQ(arena_proto->msg().i32(), 7);

  // Parse 5 elements again, reusing all 5 cleared std::string* pointers via
  // AddFromCleared().
  proto2_unittest::RepeatedStringTrim full_proto;
  for (int i = 0; i < 5; ++i) {
    full_proto.add_mini_string(absl::StrCat("full_", i));
  }
  ASSERT_TRUE(arena_proto->ParseFromString(full_proto.SerializeAsString()));

  EXPECT_EQ(arena_proto->mini_string().size(), 5);
  EXPECT_EQ(arena_proto->mini_string().Capacity(), 5);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(arena_proto->mini_string(i), absl::StrCat("full_", i));
  }
}

// RepeatedField allocates power-of-two byte sizes for its backing storage:
// HeapRep header (std::max(8, sizeof(Element)) bytes) +
// sizeof(Element) * capacity.
// Power-of-two allocations (32B, 64B, 128B, 256B, 512B, ...) correspond to
// capacities of:
//   - 1B elements (bool): 8 (SOO), 24, 56, ...
//   - 4B elements (int32, fixed32, enum): 2 (SOO), 6, 14, 30, ...
//   - 8B elements (int64, fixed64): 1 (SOO), 3, 7, 15, 31, ...
//   - 16B elements (Cord): 0 (SOO), 1, 3, 7, 15, 31, ...
// We choose 25 elements because it is above the minimum heap allocation clamp
// for all element sizes (including 24 for 1B bool), falls strictly between
// capacity boundaries (24 < 25 < 56, 14 < 25 < 30, 15 < 25 < 31), and is not
// 8-byte aligned for 1B (25 -> 32) or 4B (25 -> 26).
// When trimmed on an arena, the unused tail space is returned in place down
// to the next 8-byte alignment boundary:
//   - 1B elements: 32
//   - 4B elements: 26
//   - 8B elements: 25
//   - 16B elements: 25
proto2_unittest::RepeatedFieldTrim MakeRepeatedFieldTrimTestProto(int count) {
  proto2_unittest::RepeatedFieldTrim source;
  for (int i = 0; i < count; ++i) {
    source.add_fast_fixed32(i);
    source.add_fast_bool(i % 2 == 0);
    source.add_fast_enum(proto2_unittest::RepeatedFieldTrim::LARGE_TEN);
    source.add_fast_packed_enum(proto2_unittest::RepeatedFieldTrim::LARGE_TEN);
    source.add_fast_small_enum(proto2_unittest::RepeatedFieldTrim::SMALL_ONE);
    source.add_fast_packed_small_enum(
        proto2_unittest::RepeatedFieldTrim::SMALL_ONE);
    source.add_fast_packed_fixed32(i);
    source.add_fast_packed_int32(i);

    source.add_mini_fixed32(i);
    source.add_mini_fixed64(i);
    source.add_mini_int64(i);
    source.add_mini_packed_int32(i);
    source.add_mini_packed_fixed32(i);
  }
  return source;
}

enum class PrescanMode {
  kNever,
  kFastOnly,
  kAlways,
};

template <typename T>
int ExpectedHeapCapacity(int count, PrescanMode prescan = PrescanMode::kNever) {
  RepeatedField<T> field;
  // When PROTOBUF_FORCE_SPLIT is enabled, all fields are split and use
  // MiniParse instead of the fast path, so kFastOnly fields do not pre-scan.
  if (prescan == PrescanMode::kAlways ||
      (prescan == PrescanMode::kFastOnly &&
       !internal::ForceSplitFieldsInProtoc())) {
    field.Reserve(count);
  } else {
    while (field.Capacity() < count) {
      field.Reserve(field.Capacity() + 1);
    }
  }
  return field.Capacity();
}

TEST(GeneratedMessageTctableLiteTest, RepeatedFieldTrimmedOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  const std::string serialized =
      MakeRepeatedFieldTrimTestProto(25).SerializeAsString();

  // On the heap (no arena), capacity is not trimmed. Fields that do not
  // pre-scan grow by doubling, while fields that pre-scan on the heap
  // reserve 25 elements directly.
  proto2_unittest::RepeatedFieldTrim heap_proto;
  ASSERT_TRUE(heap_proto.ParseFromString(serialized));
  EXPECT_EQ(heap_proto.fast_fixed32().Capacity(),
            ExpectedHeapCapacity<uint32_t>(25));
  EXPECT_EQ(heap_proto.fast_bool().Capacity(),
            ExpectedHeapCapacity<bool>(25, PrescanMode::kFastOnly));
  EXPECT_EQ(heap_proto.fast_enum().Capacity(),
            ExpectedHeapCapacity<int32_t>(25));
  EXPECT_EQ(heap_proto.fast_packed_enum().Capacity(),
            ExpectedHeapCapacity<int32_t>(25));
  EXPECT_EQ(heap_proto.fast_small_enum().Capacity(),
            ExpectedHeapCapacity<int32_t>(25));
  EXPECT_EQ(heap_proto.fast_packed_small_enum().Capacity(),
            ExpectedHeapCapacity<int32_t>(25, PrescanMode::kFastOnly));
  EXPECT_EQ(heap_proto.fast_packed_fixed32().Capacity(),
            ExpectedHeapCapacity<uint32_t>(25, PrescanMode::kAlways));
  EXPECT_EQ(heap_proto.fast_packed_int32().Capacity(),
            ExpectedHeapCapacity<int32_t>(25, PrescanMode::kFastOnly));
  EXPECT_EQ(heap_proto.mini_fixed32().Capacity(),
            ExpectedHeapCapacity<uint32_t>(25));
  EXPECT_EQ(heap_proto.mini_fixed64().Capacity(),
            ExpectedHeapCapacity<uint64_t>(25));
  EXPECT_EQ(heap_proto.mini_int64().Capacity(),
            ExpectedHeapCapacity<int64_t>(25));
  EXPECT_EQ(heap_proto.mini_packed_int32().Capacity(),
            ExpectedHeapCapacity<int32_t>(25));
  EXPECT_EQ(heap_proto.mini_packed_fixed32().Capacity(),
            ExpectedHeapCapacity<uint32_t>(25, PrescanMode::kAlways));

  // On an arena, capacity is trimmed down to the 8-byte aligned number of
  // elements. Use a large enough initial block so that no field overflows an
  // arena block mid-growth and populates the arena's cached_blocks_ freelist
  // (allocations served from cached_blocks_ are not at the tail of the arena
  // and cannot be trimmed).
  ArenaOptions options;
  options.start_block_size = 4096;
  Arena arena(options);
  auto* arena_proto = Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);
  ASSERT_TRUE(arena_proto->ParseFromString(serialized));
  EXPECT_EQ(arena_proto->fast_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_bool().Capacity(), 32);
  EXPECT_EQ(arena_proto->fast_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_small_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_small_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_int32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_fixed64().Capacity(), 25);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 25);
  EXPECT_EQ(arena_proto->mini_packed_int32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_packed_fixed32().Capacity(), 26);

  // Also test with 3 elements: for 4-byte elements, 3 exceeds SOO (2), and the
  // initial heap allocation is clamped to 32 bytes (capacity 6) even when
  // pre-reserved (or for packed varints < 16 bytes, grown via AddWithArena to
  // capacity 6). On an arena, TryShrinkToFit must trim capacity from 6 down to
  // 4 (24 bytes).
  auto* small_arena_proto =
      Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);
  ASSERT_TRUE(small_arena_proto->ParseFromString(
      MakeRepeatedFieldTrimTestProto(/*count=*/3).SerializeAsString()));
  EXPECT_EQ(small_arena_proto->fast_fixed32().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_enum().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_packed_enum().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_small_enum().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_packed_small_enum().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_packed_fixed32().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->fast_packed_int32().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->mini_fixed32().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->mini_packed_int32().Capacity(), 4);
  EXPECT_EQ(small_arena_proto->mini_packed_fixed32().Capacity(), 4);
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedFieldTrimmedOnArenaFragmentedInput) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  proto2_unittest::RepeatedFieldTrim source =
      MakeRepeatedFieldTrimTestProto(25);

  ArenaOptions options;
  options.start_block_size = 4096;
  Arena arena(options);
  auto* arena_proto = Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);

  // We use an intrusive input stream to verify the repeated field at every step
  // of the way.
  // We want to make sure the capacity is not shrunk prematurely. If it is, it
  // means we didn't loop in the parser until we saw the whole input for the
  // field.
  IntrusiveTestZeroCopyInputStream stream(source.SerializeAsString(), [&] {
    EXPECT_THAT(arena_proto->fast_fixed32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_bool().Capacity(), AnyOf(8, 24, 32, 56));
    EXPECT_THAT(arena_proto->fast_enum().Capacity(), AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_packed_enum().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_small_enum().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_packed_small_enum().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_packed_fixed32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->fast_packed_int32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->mini_fixed32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->mini_fixed64().Capacity(),
                AnyOf(1, 3, 7, 15, 25, 31));
    EXPECT_THAT(arena_proto->mini_int64().Capacity(),
                AnyOf(1, 3, 7, 15, 25, 31));
    EXPECT_THAT(arena_proto->mini_packed_int32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
    EXPECT_THAT(arena_proto->mini_packed_fixed32().Capacity(),
                AnyOf(2, 6, 14, 26, 30));
  });

  // On an arena, capacity is trimmed down to the 8-byte aligned number of
  // elements.
  ASSERT_TRUE(arena_proto->ParseFromZeroCopyStream(&stream));
  EXPECT_EQ(arena_proto->fast_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_bool().Capacity(), 32);
  EXPECT_EQ(arena_proto->fast_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_small_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_small_enum().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->fast_packed_int32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_fixed32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_fixed64().Capacity(), 25);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 25);
  EXPECT_EQ(arena_proto->mini_packed_int32().Capacity(), 26);
  EXPECT_EQ(arena_proto->mini_packed_fixed32().Capacity(), 26);
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedFieldTrimmedDiscontiguousChunksOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  Arena arena;
  auto* arena_proto = Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);

  // Serialize fields out of order so that mini_int64 arrives in two chunks.
  // Chunk 1 has 5 elements, which requires a 64-byte allocation (capacity 7)
  // and is trimmed down to 5 elements (48 bytes, a non-power-of-two size).
  // Chunk 2 has a single int, so no allocations needed. Because no arena
  // allocation occurred for chunk 2, chunk 1's non-power-of-two allocation
  // remains at the tail of the arena. When chunk 3 arrives, TryGrowTail
  // succeeds in growing chunk 1's allocation in place, which is then trimmed to
  // the final size (6 elements).

  proto2_unittest::RepeatedFieldTrim chunk1;
  for (int i = 0; i < 5; ++i) {
    chunk1.add_mini_int64(i);
  }
  ASSERT_TRUE(arena_proto->ParseFromString(chunk1.SerializeAsString()));

  EXPECT_EQ(arena_proto->mini_int64().size(), 5);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 5);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(arena_proto->mini_int64(i), i);
  }
  const void* buf = arena_proto->mini_int64().data();

  proto2_unittest::RepeatedFieldTrim chunk2;
  chunk2.set_i32(7);
  proto2_unittest::RepeatedFieldTrim chunk3;
  chunk3.add_mini_int64(5);
  ASSERT_TRUE(arena_proto->MergeFromString(
      absl::StrCat(chunk2.SerializeAsString(), chunk3.SerializeAsString())));

  // Verify that we grew in place.
  EXPECT_EQ(buf, arena_proto->mini_int64().data());

  EXPECT_EQ(arena_proto->i32(), 7);
  EXPECT_EQ(arena_proto->mini_int64().size(), 6);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 6);
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(arena_proto->mini_int64(i), i);
  }
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedFieldTrimmedDiscontiguousChunksWithInterveningAllocationOnArena) {
  if (sizeof(void*) == 4) {
    GTEST_SKIP() << "Calculations are only valid in 64-bit";
  }
  Arena arena;
  auto* arena_proto = Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);

  proto2_unittest::RepeatedFieldTrim chunk1;
  for (int i = 0; i < 5; ++i) {
    chunk1.add_mini_int64(i);
  }
  ASSERT_TRUE(arena_proto->ParseFromString(chunk1.SerializeAsString()));

  EXPECT_EQ(arena_proto->mini_int64().size(), 5);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 5);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(arena_proto->mini_int64(i), i);
  }
  const void* buf = arena_proto->mini_int64().data();

  // Chunk 1 parses 5 elements for mini_int64, which trims down to 5 elements
  // (48 bytes, non-power-of-two).
  // Chunk 2 parses a message field, which causes an allocation on the arena.
  // When chunk 3 arrives with another mini_int64 element, chunk 1's allocation
  // is no longer at the arena tail, so TryGrowTail fails. mini_int64 must
  // allocate a new buffer on the arena, copy the previous elements, and then
  // trim the new buffer at the tail down to 6 elements.
  proto2_unittest::RepeatedFieldTrim chunk2;
  chunk2.mutable_msg()->set_i32(7);
  proto2_unittest::RepeatedFieldTrim chunk3;
  chunk3.add_mini_int64(5);
  ASSERT_TRUE(arena_proto->MergeFromString(
      absl::StrCat(chunk2.SerializeAsString(), chunk3.SerializeAsString())));

  // Verify that it had to reallocate.
  EXPECT_NE(buf, arena_proto->mini_int64().data());

  EXPECT_TRUE(arena_proto->has_msg());
  EXPECT_EQ(arena_proto->mini_int64().size(), 6);
  EXPECT_EQ(arena_proto->mini_int64().Capacity(), 6);
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(arena_proto->mini_int64(i), i);
  }
}

TEST(GeneratedMessageTctableLiteTest,
     RepeatedFieldTrimmedEmptyPayloadOnReusedMessageOnArena) {
  Arena arena;
  auto* arena_proto = Arena::Create<proto2_unittest::RepeatedFieldTrim>(&arena);

  for (int i = 0; i < 5; ++i) {
    arena_proto->add_fast_packed_enum(
        proto2_unittest::RepeatedFieldTrim::LARGE_TEN);
  }
  EXPECT_GT(arena_proto->fast_packed_enum().Capacity(), 2);

  // Reuse the message by parsing an empty packed payload for field 4
  // (fast_packed_enum: tag = (4 << 3) | 2 = 0x22, length = 0).
  ASSERT_TRUE(arena_proto->ParseFromString(absl::string_view("\x22\x00", 2)));
  EXPECT_EQ(arena_proto->fast_packed_enum().size(), 0);
  EXPECT_GT(arena_proto->fast_packed_enum().Capacity(), 0);
  EXPECT_GT(arena_proto->fast_packed_enum().SpaceUsedExcludingSelfLong(), 0);

  // Allocate on the arena to move the tail past fast_packed_enum's buffer, then
  // grow fast_packed_enum so the old buffer is returned to the arena.
  arena_proto->mutable_msg()->set_i32(7);
  arena_proto->add_fast_packed_enum(
      proto2_unittest::RepeatedFieldTrim::LARGE_TEN);
  EXPECT_EQ(arena_proto->fast_packed_enum().size(), 1);
}


TEST(GeneratedTcTableLiteTest, MessageNameCharOverflowIfSigned) {
  using ReproProto = proto2_unittest::
      MessageNameOfSize112_AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA;  // NOLINT
  ASSERT_EQ(ReproProto::descriptor()->full_name().size(), 128);

  ReproProto message;
  std::string serialized = "\x0A\x03\xFF\xFF\xFF";
  EXPECT_FALSE(message.ParseFromString(serialized));
}

TEST(GeneratedTcTableLiteTest, FieldNameLongNameSignExtensionBugRealProto) {
  using ReproProto = proto2_unittest::MessageWithLongFieldName;
  ASSERT_EQ(ReproProto::descriptor()->FindFieldByNumber(1)->name().size(), 128);
  ReproProto message;
  std::string serialized = "\x0A\x03\xFF\xFF\xFF";
  EXPECT_FALSE(message.ParseFromString(serialized));
}


TEST(TcParserTest, OobGenReproduction) {
  constexpr int kStartFieldNumber = 33;
  constexpr int kFieldSpacing = TailCallTableInfo::kMaxSkipEntrySpacing;

  constexpr int kTargetSkipEntryNum = 0xFFFF;
  constexpr int kTargetDistance = kTargetSkipEntryNum * /* bits-per-entry */ 16;
  constexpr int kLastStepSpacing = kTargetDistance % kFieldSpacing;

  // Each field spaced kFieldSpacing apart adds (kFieldSpacing / 16) entries
  // to the skip table block.
  constexpr int kEntriesPerField = kFieldSpacing / 16;

  // We want to overflow the uint16_t entry count (65535).
  // The first field adds 1 entry, and each subsequent field adds
  // kEntriesPerField. We want total_entries >= 65536 to overflow. 1 +
  // kEntriesPerField * (kNumFields - 1) >= 65536 kNumFields - 1 >= (65536 - 1)
  // / kEntriesPerField (round up)
  constexpr int kTargetEntries = 65536;
  constexpr int kNumFields =
      (kTargetEntries - 1 + kEntriesPerField - 1) / kEntriesPerField + 1;

  // The count wraps to:
  constexpr int kTotalEntries = 1 + kEntriesPerField * (kNumFields - 1);
  constexpr int kWrappedCount = kTotalEntries % 65536;
  static_assert(kWrappedCount == 3,
                "Wrapped count must be 3 to trigger the bug");

  // entries[kWrappedCount] (entries[3]) is a filler entry for the first field.
  // Filler entries have skipmap = 0xFFFF and field_entry_offset = 1.
  // Reinterpreted fstart = skipmap | (field_entry_offset << 16) =
  // 0xFFFF | (1 << 16) = 131071. We need target field number > fstart to
  // trigger OOB.
  constexpr int kReinterpretedFstart = 0xFFFF | (1 << 16);
  constexpr int kTargetFieldNumber = kReinterpretedFstart + 1;  // 131072

  FileDescriptorProto file_proto;
  file_proto.set_name("poc.proto");
  file_proto.set_syntax("editions");
  file_proto.set_edition(Edition::EDITION_2023);

  DescriptorProto* message_proto = file_proto.add_message_type();
  message_proto->set_name("M");

  int fnum = kStartFieldNumber;
  for (int i = 0; i < kNumFields; ++i) {
    FieldDescriptorProto* field = message_proto->add_field();
    field->set_name(absl::StrCat("f_", i));
    field->set_number(fnum);
    field->set_label(FieldDescriptorProto::LABEL_OPTIONAL);
    field->set_type(FieldDescriptorProto::TYPE_INT32);

    // We need to adjust one of them to ensure exact 0xFFFF overflow.
    fnum += i == kNumFields - 2 ? kLastStepSpacing : kFieldSpacing;
  }

  DescriptorPool pool;
  pool.EnforceProtoLimits(false);
  const FileDescriptor* file_desc = pool.BuildFile(file_proto);
  ASSERT_NE(file_desc, nullptr);

  const Descriptor* desc = file_desc->FindMessageTypeByName("M");
  ASSERT_NE(desc, nullptr);

  DynamicMessageFactory factory(&pool);
  std::unique_ptr<Message> msg(factory.GetPrototype(desc)->New());

  std::string payload;
  {
    io::StringOutputStream output(&payload);
    io::CodedOutputStream coded_output(&output);
    coded_output.WriteVarint32(WireFormatLite::MakeTag(
        kTargetFieldNumber, WireFormatLite::WIRETYPE_VARINT));
    coded_output.WriteVarint32(1);  // value
  }

  (void)msg->ParseFromString(payload);
}


}  // namespace internal
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
