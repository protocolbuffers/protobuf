// Protocol Buffers - Google's data interchange format
// Copyright 2026 Google LLC
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

use addressbook_rust_proto::Person;
use protobuf::prelude::*;

#[test]
fn round_trip_addressbook_proto() {
    let mut person = Person::new();
    person.set_name("Alice");
    person.set_id(123);
    person.last_updated_mut().set_seconds(42);

    let serialized = person.serialize().unwrap();
    let parsed = Person::parse(&serialized).unwrap();

    assert_eq!(parsed.name(), "Alice");
    assert_eq!(parsed.id(), 123);
    assert_eq!(parsed.last_updated().seconds(), 42);
}
