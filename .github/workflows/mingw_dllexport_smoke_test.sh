#!/usr/bin/env bash
# Compile-only MinGW smoke test for generated code that uses a custom
# dllexport_decl.
#
# MinGW GCC rejects dllexport on const definitions ("external linkage
# required for symbol ... because of dllexport attribute"), which broke
# downstream users generating code with dllexport_decl (see #20822 and
# its regression via #26682/#26683). Protobuf's own builds never hit
# this because PROTOBUF_EXPORT only expands to __declspec(dllexport)
# for MSVC (see port_def.inc), so a plain MinGW build of protobuf
# would not catch it. Generating a sample with a custom dllexport_decl
# and compiling it with the MinGW compiler does.
#
# Env overrides (for local testing):
#   PROTOC_BIN   protoc to use instead of building one
#   BUILD_DIR    protoc build directory (default: build-mingw-dllexport)
#   CXX_MINGW    MinGW C++ compiler (default: x86_64-w64-mingw32-g++)
#   ABSL_SRC     Abseil headers directory (default: autodetected)

set -euo pipefail

CXX_MINGW="${CXX_MINGW:-x86_64-w64-mingw32-g++}"
BUILD_DIR="${BUILD_DIR:-build-mingw-dllexport}"
PROTOC_BIN="${PROTOC_BIN:-}"

if [ -z "$PROTOC_BIN" ]; then
  cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -Dprotobuf_BUILD_TESTS=OFF \
    -Dprotobuf_BUILD_CONFORMANCE=OFF \
    -Dprotobuf_BUILD_EXAMPLES=OFF \
    -Dprotobuf_WITH_ZLIB=OFF \
    -Dprotobuf_FORCE_FETCH_DEPENDENCIES=ON
  cmake --build "$BUILD_DIR" --target protoc --parallel
  PROTOC_BIN="$BUILD_DIR/protoc"
fi

ABSL_SRC="${ABSL_SRC:-}"
if [ -z "$ABSL_SRC" ]; then
  if [ -d "$BUILD_DIR/_deps/absl-src" ]; then
    ABSL_SRC="$BUILD_DIR/_deps/absl-src"
  else
    echo "error: Abseil headers not found; set ABSL_SRC" >&2
    exit 1
  fi
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

cat > "$WORK_DIR/sample.proto" <<'EOF'
syntax = "proto2";

package mingw_dllexport_test;

enum Color {
  COLOR_RED = 0;
  COLOR_GREEN = 1;
}

message Outer {
  message Inner {
    repeated double vals = 1;
    optional string name = 2;
  }

  optional Inner inner = 1;
  optional Color color = 2;
  repeated Inner inners = 3;

  extensions 100 to 199;
}

extend Outer {
  optional string extra_note = 100;
}
EOF

"$PROTOC_BIN" \
  --cpp_out=dllexport_decl=TEST_EXPORT:"$WORK_DIR" \
  -I "$WORK_DIR" "$WORK_DIR/sample.proto"

# Producer side: the generated definitions must compile when
# TEST_EXPORT is an actual dllexport (this is what used to fail).
"$CXX_MINGW" -std=c++17 -c "$WORK_DIR/sample.pb.cc" \
  -I "$WORK_DIR" -I src -I third_party/utf8_range -I "$ABSL_SRC" \
  -DTEST_EXPORT='__declspec(dllexport)' \
  -o "$WORK_DIR/sample.pb.o"

# Consumer side: the generated declarations must also compile when
# TEST_EXPORT is a dllimport.
echo '#include "sample.pb.h"' > "$WORK_DIR/consumer.cc"
"$CXX_MINGW" -std=c++17 -fsyntax-only "$WORK_DIR/consumer.cc" \
  -I "$WORK_DIR" -I src -I third_party/utf8_range -I "$ABSL_SRC" \
  -DTEST_EXPORT='__declspec(dllimport)'

echo "MinGW dllexport compile smoke test passed"
