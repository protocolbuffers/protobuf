#!/bin/bash
set -euo pipefail
BINARY_PATH=$1
NM_TOOL=$2
PLATFORM=$3

if [[ "${PLATFORM}" == "not_supported" ]]; then
  echo "Platform not supported for this test, skipping."
  exit 0
fi

if [[ "${PLATFORM}" == "wasm" ]]; then
  echo "Platform is wasm"
  echo "File type of ${BINARY_PATH} (following symlinks) is:"
  file_type=$(file -L "${BINARY_PATH}")
  echo "${file_type}"
  # Extract wasm file from tarball if needed
  if [[ "${file_type}" == *"tar archive"* ]]; then
    echo "Extracting tarball to ${TEST_TMPDIR}..."
    tar -xf "${BINARY_PATH}" -C "${TEST_TMPDIR}"
    BINARY_PATH="${TEST_TMPDIR}/treeshaking_app.wasm"
    echo "New target file: ${BINARY_PATH}"
  fi
fi

# Capture nm output once so $NM_TOOL failures are never masked by pipelines.
NM_OUTPUT=$("${NM_TOOL}" -C "${BINARY_PATH}")

function check_symbol() {
  local pattern=$1
  local expected=$2 # "true" or "false"
  local symbols
  symbols=$(grep "${pattern}" <<< "${NM_OUTPUT}" || true)

  if [[ "${expected}" == "true" && -z "${symbols}" ]]; then
    echo "FAIL: Expected symbol ${pattern} not found" && exit 1
  elif [[ "${expected}" == "false" && -n "${symbols}" ]]; then
    echo "FAIL: Unused symbol matching '${pattern}' found in binary:"
    echo "${symbols}"
    exit 1
  fi
}

function check_no_unique_unused_symbols() {
  local pattern=$1

  # Under -c opt, LLVM/ICF can fold trivial identical Rust methods (such as
  # as_view/raw_msg) of UnusedMessage onto the exact same code address as
  # UsedMessage, leaving zero-byte symbol aliases at that live address.
  # Reject any UnusedMessage symbol that does not alias a live non-matching
  # text symbol at a non-zero address.
  local leaked
  leaked=$(awk -v pat="${pattern}" '
    {
      if ($1 ~ /^[0-9a-fA-F]+$/ && $1 !~ /^0+$/ && ($2 == "T" || $2 == "t")) {
        if ($0 ~ pat) {
          unused[NR] = $0
          unused_addr[NR] = $1
        } else {
          live_text_addr[$1] = 1
        }
      } else if ($0 ~ pat) {
        unaliased[NR] = $0
      }
    }
    END {
      for (i in unaliased) print unaliased[i]
      for (i in unused) {
        if (!(unused_addr[i] in live_text_addr)) print unused[i]
      }
    }
  ' <<< "${NM_OUTPUT}")

  if [[ -n "${leaked}" ]]; then
    echo "FAIL: Non-aliased unused symbols matching '${pattern}' found in binary:"
    echo "${leaked}"
    exit 1
  fi
}

# Verify Rust/C++ Thunks (C++ Kernel) and that no UnusedMessage code/data remains.
check_symbol "UsedMessage_new" "true"
check_symbol "UnusedMessage_new" "false"
check_symbol "secret_data" "false"
check_no_unique_unused_symbols "UnusedMessage"
