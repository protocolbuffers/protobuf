#!/usr/bin/ruby

# generated_code.rb is in the same directory as this test.
$LOAD_PATH.unshift(File.expand_path(File.dirname(__FILE__)))

require 'basic_test_proto2_pb'
require 'generated_code_pb'
require 'google/protobuf/well_known_types'
require 'test/unit'

module CaptureWarnings
  @@warnings = nil

  module_function

  def warn(message, category: nil, **kwargs)
    if @@warnings
      @@warnings << message
    else
      super
    end
  end

  def capture
    @@warnings = []
    yield
    @@warnings
  ensure
    @@warnings = nil
  end
end

Warning.extend CaptureWarnings

def hex2bin(s)
  s.scan(/../).map { |x| x.hex.chr }.join
end

class NonConformantNumericsTest < Test::Unit::TestCase
  def test_empty_json_numerics
    assert_raises Google::Protobuf::ParseError do
      msg = ::BasicTestProto2::TestMessage.decode_json('{"optionalInt32":""}')
    end
  end

  def test_trailing_non_numeric_characters
    assert_raises Google::Protobuf::ParseError do
      msg = ::BasicTestProto2::TestMessage.decode_json('{"optionalDouble":"123abc"}')
    end
  end
end

class EncodeDecodeTest < Test::Unit::TestCase
  def test_discard_unknown
    # Test discard unknown in message.
    unknown_msg = A::B::C::TestUnknown.new(:unknown_field => 1)
    from = A::B::C::TestUnknown.encode(unknown_msg)
    m = A::B::C::TestMessage.decode(from)
    Google::Protobuf.discard_unknown(m)
    to = A::B::C::TestMessage.encode(m)
    assert_empty to
    # Test discard unknown for singular message field.
    unknown_msg = A::B::C::TestUnknown.new(
            :optional_unknown =>
            A::B::C::TestUnknown.new(:unknown_field => 1))
    from = A::B::C::TestUnknown.encode(unknown_msg)
    m = A::B::C::TestMessage.decode(from)
    Google::Protobuf.discard_unknown(m)
    to = A::B::C::TestMessage.encode(m.optional_msg)
    assert_empty to
    # Test discard unknown for repeated message field.
    unknown_msg = A::B::C::TestUnknown.new(
            :repeated_unknown =>
            [A::B::C::TestUnknown.new(:unknown_field => 1)])
    from = A::B::C::TestUnknown.encode(unknown_msg)
    m = A::B::C::TestMessage.decode(from)
    Google::Protobuf.discard_unknown(m)
    to = A::B::C::TestMessage.encode(m.repeated_msg[0])
    assert_empty to
    # Test discard unknown for map value message field.
    unknown_msg = A::B::C::TestUnknown.new(
            :map_unknown =>
            {"" => A::B::C::TestUnknown.new(:unknown_field => 1)})
    from = A::B::C::TestUnknown.encode(unknown_msg)
    m = A::B::C::TestMessage.decode(from)
    Google::Protobuf.discard_unknown(m)
    to = A::B::C::TestMessage.encode(m.map_string_msg[''])
    assert_empty to
    # Test discard unknown for oneof message field.
    unknown_msg = A::B::C::TestUnknown.new(
            :oneof_unknown =>
            A::B::C::TestUnknown.new(:unknown_field => 1))
    from = A::B::C::TestUnknown.encode(unknown_msg)
    m = A::B::C::TestMessage.decode(from)
    Google::Protobuf.discard_unknown(m)
    to = A::B::C::TestMessage.encode(m.oneof_msg)
    assert_empty to
  end

  def test_encode_json
    msg = A::B::C::TestMessage.new({ optional_int32: 22 })
    json = msg.to_json

    to = A::B::C::TestMessage.decode_json(json)
    assert_equal 22, to.optional_int32
    msg = A::B::C::TestMessage.new({ optional_int32: 22 })
    json = msg.to_json({ preserve_proto_fieldnames: true })

    assert_match 'optional_int32', json

    to = A::B::C::TestMessage.decode_json(json)
    assert_equal 22, to.optional_int32

    msg = A::B::C::TestMessage.new({ optional_int32: 22 })
    json = A::B::C::TestMessage.encode_json(
      msg,
      { preserve_proto_fieldnames: true, emit_defaults: true }
    )

    assert_match 'optional_int32', json


    # Test for enums printing as ints.
    msg = A::B::C::TestMessage.new({ optional_enum: 1 })
    json = A::B::C::TestMessage.encode_json(
      msg, 
      { :format_enums_as_integers => true }
    )

    assert_match '"optionalEnum":1', json

    # Test for default enum being printed as int.
    msg = A::B::C::TestMessage.new({ optional_enum: 0 })
    json = A::B::C::TestMessage.encode_json(
      msg, 
      { :format_enums_as_integers => true, :emit_defaults => true }
    )

    assert_match '"optionalEnum":0', json

    # Test for repeated enums printing as ints.
    msg = A::B::C::TestMessage.new({ repeated_enum: [0,1,2,3] })
    json = A::B::C::TestMessage.encode_json(
      msg, 
      { :format_enums_as_integers => true }
    )

    assert_match '"repeatedEnum":[0,1,2,3]', json
  end

  def test_encode_json_large_message
    # Exceeds the 1024-byte initial buffer in encode_json, exercising the
    # buffer-resize retry path (including Status#clear in FFI).
    long_string = "a" * 2048
    msg = A::B::C::TestMessage.new(optional_string: long_string)
    json = A::B::C::TestMessage.encode_json(msg)
    assert_equal %Q({"optionalString":"#{long_string}"}), json
    assert_equal long_string, A::B::C::TestMessage.decode_json(json).optional_string
  end

  def test_encode_wrong_msg
    assert_raises ::ArgumentError do
      m = A::B::C::TestMessage.new(
          :optional_int32 => 1,
      )
      Google::Protobuf::Any.encode(m)
    end
  end

  def test_json_name
    msg = A::B::C::TestJsonName.new(:value => 42)
    json = msg.to_json
    assert_match json, "{\"CustomJsonName\":42}"
  end

  def test_decode_depth_limit
    msg = A::B::C::TestMessage.new(
      optional_msg: A::B::C::TestMessage.new(
        optional_msg: A::B::C::TestMessage.new(
          optional_msg: A::B::C::TestMessage.new(
            optional_msg: A::B::C::TestMessage.new(
              optional_msg: A::B::C::TestMessage.new(
              )
            )
          )
        )
      )
    )
    msg_encoded = A::B::C::TestMessage.encode(msg)
    msg_out = A::B::C::TestMessage.decode(msg_encoded)
    assert_match msg.to_json, msg_out.to_json

    assert_raises Google::Protobuf::ParseError do
      A::B::C::TestMessage.decode(msg_encoded, { recursion_limit: 4 })
    end

    msg_out = A::B::C::TestMessage.decode(msg_encoded, { recursion_limit: 5 })
    assert_match msg.to_json, msg_out.to_json
  end

  def test_encode_depth_limit
    msg = A::B::C::TestMessage.new(
      optional_msg: A::B::C::TestMessage.new(
        optional_msg: A::B::C::TestMessage.new(
          optional_msg: A::B::C::TestMessage.new(
            optional_msg: A::B::C::TestMessage.new(
              optional_msg: A::B::C::TestMessage.new(
              )
            )
          )
        )
      )
    )
    msg_encoded = A::B::C::TestMessage.encode(msg)
    msg_out = A::B::C::TestMessage.decode(msg_encoded)
    assert_match msg.to_json, msg_out.to_json

    assert_raises RuntimeError do
      A::B::C::TestMessage.encode(msg, { recursion_limit: 4 })
    end

    msg_encoded = A::B::C::TestMessage.encode(msg, { recursion_limit: 5 })
    msg_out = A::B::C::TestMessage.decode(msg_encoded)
    assert_match msg.to_json, msg_out.to_json
  end

  def test_decode_2gb_payload_without_crashing
    # Skip if JRuby
    omit "JRuby cannot create strings >= 2GB" if defined?(JRUBY_VERSION)

    # 2. Skip 32-bit: Address space cannot hold a 2GB string + overhead
    omit "Cannot test 2GB+ payloads on 32-bit systems" if 0.size <= 4

    payload = "A" * (2**31)
    assert_raises Google::Protobuf::ParseError do
      A::B::C::TestMessage.decode(payload)
    end
  end

  def test_message_init_from_hash_depth_limit_and_cycles
    build_singular = lambda do |depth|
      h = { optional_int32: 99 }
      depth.times { h = { optional_msg: h } }
      h
    end
    build_repeated = lambda do |depth|
      h = { optional_int32: 99 }
      depth.times { h = { repeated_msg: [h] } }
      h
    end
    build_map = lambda do |depth|
      h = { optional_int32: 99 }
      depth.times { h = { map_string_msg: { "k" => h } } }
      h
    end
    build_mixed = lambda do |depth|
      h = { optional_int32: 99 }
      depth.times do |i|
        h = case i % 3
            when 0 then { optional_msg: h }
            when 1 then { repeated_msg: [h] }
            else { map_string_msg: { "k" => h } }
            end
      end
      h
    end

    # Depth 100 submessage nesting succeeds across singular, repeated, map, and mixed fields:
    msg_s = A::B::C::TestMessage.new(build_singular.call(100))
    cur = msg_s
    100.times { cur = cur.optional_msg }
    assert_equal 99, cur.optional_int32

    msg_r = A::B::C::TestMessage.new(build_repeated.call(100))
    cur = msg_r
    100.times { cur = cur.repeated_msg[0] }
    assert_equal 99, cur.optional_int32

    msg_m = A::B::C::TestMessage.new(build_map.call(100))
    cur = msg_m
    100.times { cur = cur.map_string_msg["k"] }
    assert_equal 99, cur.optional_int32

    msg_mix = A::B::C::TestMessage.new(build_mixed.call(100))
    cur = msg_mix
    99.downto(0) do |i|
      cur = case i % 3
            when 0 then cur.optional_msg
            when 1 then cur.repeated_msg[0]
            else cur.map_string_msg["k"]
            end
    end
    assert_equal 99, cur.optional_int32

    # Depth 101 raises ArgumentError (never SystemStackError / StackOverflowError):
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(build_singular.call(101)) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(build_repeated.call(101)) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(build_map.call(101)) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(build_mixed.call(101)) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(build_singular.call(5000)) }

    # Cyclic Ruby Hash / Array inputs raise ArgumentError deterministically:
    cyclic_singular = {}
    cyclic_singular[:optional_msg] = cyclic_singular
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(cyclic_singular) }

    cyclic_repeated = {}
    cyclic_repeated[:repeated_msg] = [cyclic_repeated]
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(cyclic_repeated) }

    cyclic_map = {}
    cyclic_map[:map_string_msg] = { "k" => cyclic_map }
    assert_raises(ArgumentError) { A::B::C::TestMessage.new(cyclic_map) }
  end

  def test_message_init_from_hash_ordering_oneof_and_errors
    msg = A::B::C::TestMessage.new(
      oneof_msg: { optional_int32: 7 },
      repeated_msg: [
        { optional_int32: 1 },
        A::B::C::TestMessage.new(optional_int32: 2),
        { optional_int32: 3, optional_msg: { optional_int32: 4 } },
      ],
      map_string_msg: {
        "a" => { optional_int32: 10 },
        "b" => A::B::C::TestMessage.new(optional_int32: 20),
        "c" => { optional_int32: 30, optional_msg: { optional_int32: 40 } },
      }
    )
    assert_equal :oneof_msg, msg.my_oneof
    assert_equal 7, msg.oneof_msg.optional_int32
    assert_equal [1, 2, 3], msg.repeated_msg.map(&:optional_int32)
    assert_equal 4, msg.repeated_msg[2].optional_msg.optional_int32
    assert_equal [10, 20, 30], %w[a b c].map { |k| msg.map_string_msg[k].optional_int32 }
    assert_equal 40, msg.map_string_msg["c"].optional_msg.optional_int32

    assert_raises(ArgumentError) { A::B::C::TestMessage.new(repeated_msg: [{ unknown_field: 1 }]) }
    assert_raises(Google::Protobuf::TypeError) { A::B::C::TestMessage.new(map_string_msg: { "k" => { optional_int32: "bad" } }) }
  end

  def test_encode_decode_arity
    msg = A::B::C::TestMessage.new(optional_int32: 42)
    assert_raises(ArgumentError) { A::B::C::TestMessage.encode }
    assert_raises(ArgumentError) { A::B::C::TestMessage.encode(msg, {}, :extra) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.encode_json }
    assert_raises(ArgumentError) { A::B::C::TestMessage.encode_json(msg, {}, :extra) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.decode }
    assert_raises(ArgumentError) { A::B::C::TestMessage.decode("", {}, :extra) }
    assert_raises(ArgumentError) { A::B::C::TestMessage.decode_json }
    assert_raises(ArgumentError) { A::B::C::TestMessage.decode_json("{}", {}, :extra) }
  end

end
