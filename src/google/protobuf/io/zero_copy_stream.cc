// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: kenton@google.com (Kenton Varda)
//  Based on original Protocol Buffers design by
//  Sanjay Ghemawat, Jeff Dean, and others.

#include "google/protobuf/io/zero_copy_stream.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "absl/log/absl_log.h"
#include "absl/strings/cord.h"
#include "absl/strings/cord_buffer.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"

// Must be included last.
#include "google/protobuf/port_def.inc"

namespace google {
namespace protobuf {
namespace io {

namespace {

// Consume only the bytes that fit in both views.
size_t CopyChunk(absl::string_view& src, absl::Span<char>& dst) {
  const size_t n = src.copy(dst.data(), dst.size());
  src.remove_prefix(n);
  dst.remove_prefix(n);
  return n;
}

}  // namespace

bool ZeroCopyInputStream::ReadCord(absl::Cord* cord, int count) {
  if (count <= 0) return true;

  absl::CordBuffer buffer = cord->GetAppendBuffer(count);
  absl::Span<char> out = buffer.available_up_to(count);
  while (count > 0) {
    const void* data;
    int size;
    if (!Next(&data, &size)) {
      cord->Append(std::move(buffer));
      return false;
    }
    if (size == 0) continue;

    const int take = std::min(size, count);
    absl::string_view in(static_cast<const char*>(data), take);
    while (!in.empty()) {
      if (out.empty()) {
        cord->Append(std::move(buffer));
        buffer = absl::CordBuffer::CreateWithDefaultLimit(count);
        out = buffer.available_up_to(count);
      }
      const size_t copied = CopyChunk(in, out);
      buffer.IncreaseLengthBy(copied);
      count -= static_cast<int>(copied);
    }
    // Finish using the borrowed bytes before calling another stream method.
    if (size > take) BackUp(size - take);
  }
  cord->Append(std::move(buffer));
  return true;
}

bool ZeroCopyOutputStream::WriteCord(const absl::Cord& cord) {
  if (cord.empty()) return true;

  absl::Span<char> out;
  for (absl::string_view fragment : cord.Chunks()) {
    while (!fragment.empty()) {
      if (out.empty()) {
        void* data;
        int size;
        if (!Next(&data, &size)) return false;
        if (size == 0) continue;
        out = absl::MakeSpan(static_cast<char*>(data), size);
      }
      CopyChunk(fragment, out);
    }
  }
  BackUp(static_cast<int>(out.size()));
  return true;
}

bool ZeroCopyOutputStream::WriteAliasedRaw(const void* /* data */,
                                           int /* size */) {
  ABSL_LOG(FATAL) << "This ZeroCopyOutputStream doesn't support aliasing. "
                     "Reaching here usually means a ZeroCopyOutputStream "
                     "implementation bug.";
  return false;
}

}  // namespace io
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
