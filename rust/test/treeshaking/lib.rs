// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

use treeshaking_rust_proto::UsedMessage;

/// Exercises `UsedMessage` to test protobuf Rust message-level treeshaking.
pub fn treeshaking_run() {
    let mut msg = UsedMessage::new();
    msg.set_id(42);
    println!("Used ID: {}", msg.id());
}
