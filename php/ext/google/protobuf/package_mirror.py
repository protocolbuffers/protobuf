#!/usr/bin/env python3
# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

"""Mirrors the PHP protobuf C extension files into a standalone PIE package."""

import os
import shutil
import sys

EXT_FILES = (
    'arena.c',
    'arena.h',
    'array.c',
    'array.h',
    'composer.json',
    'config.m4',
    'config.w32',
    'convert.c',
    'convert.h',
    'def.c',
    'def.h',
    'map.c',
    'map.h',
    'message.c',
    'message.h',
    'names.c',
    'names.h',
    'php-upb.c',
    'php-upb.h',
    'php_protobuf.h',
    'print_options.c',
    'print_options.h',
    'protobuf.c',
    'protobuf.h',
    'README.md',
    'wkt.inc',
)

UTF8_RANGE_FILES = (
    'LICENSE',
    'README.md',
    'utf8_range.c',
    'utf8_range.h',
    'utf8_range_neon.inc',
    'utf8_range_sse.inc',
)

UPB_LICENSE_HEADER = (
    "// Protocol Buffers - Google's data interchange format\n"
    '// Copyright 2023 Google LLC.  All rights reserved.\n'
    '//\n'
    '// Use of this source code is governed by a BSD-style\n'
    '// license that can be found in the LICENSE file or at\n'
    '// https://developers.google.com/open-source/licenses/bsd\n\n'
)


def copy_required_files(src_dir, dst_dir, filenames):
  """Copies required files from src_dir to dst_dir, failing if any are missing."""
  os.makedirs(dst_dir, exist_ok=True)
  missing = []
  for filename in filenames:
    src_path = os.path.join(src_dir, filename)
    if not os.path.isfile(src_path):
      missing.append(src_path)
      continue
    dst_path = os.path.join(dst_dir, filename)
    shutil.copy2(src_path, dst_path)
    print(f'Copied: {src_path} -> {dst_path}')
  if missing:
    print(
        'Error: Missing required source files:\n  ' + '\n  '.join(missing),
        file=sys.stderr,
    )
    sys.exit(1)


def main():
  src_root = sys.argv[1] if len(sys.argv) > 1 else 'protobuf'
  dst_root = sys.argv[2] if len(sys.argv) > 2 else '.'

  ext_src_dir = os.path.join(src_root, 'php', 'ext', 'google', 'protobuf')
  utf8_range_src_dir = os.path.join(src_root, 'third_party', 'utf8_range')

  if not os.path.isdir(ext_src_dir):
    print(
        f'Error: Extension source directory not found: {ext_src_dir}',
        file=sys.stderr,
    )
    sys.exit(1)

  if not os.path.isdir(utf8_range_src_dir):
    fallback_dir = os.path.join(ext_src_dir, 'third_party', 'utf8_range')
    if os.path.isdir(fallback_dir):
      utf8_range_src_dir = fallback_dir
    else:
      print(
          f'Error: utf8_range source directory not found: {utf8_range_src_dir}',
          file=sys.stderr,
      )
      sys.exit(1)

  print(f'Syncing PHP extension files from {src_root} to {dst_root}...')

  copy_required_files(ext_src_dir, dst_root, EXT_FILES)
  copy_required_files(
      utf8_range_src_dir,
      os.path.join(dst_root, 'third_party', 'utf8_range'),
      UTF8_RANGE_FILES,
  )
  copy_required_files(src_root, dst_root, ('LICENSE',))

  contributing_src = os.path.join(src_root, 'CONTRIBUTING.md')
  if os.path.isfile(contributing_src):
    contributing_dst = os.path.join(dst_root, 'CONTRIBUTING.md')
    shutil.copy2(contributing_src, contributing_dst)
    print(f'Copied: {contributing_src} -> {contributing_dst}')

  # Ensure amalgamated upb files include the license header
  for upb_file in ('php-upb.c', 'php-upb.h'):
    upb_path = os.path.join(dst_root, upb_file)
    with open(upb_path, 'r', encoding='utf-8') as f:
      content = f.read()
    if not content.startswith('// Protocol Buffers'):
      with open(upb_path, 'w', encoding='utf-8') as f:
        f.write(UPB_LICENSE_HEADER + content)

  print('Sync completed successfully.')


if __name__ == '__main__':
  main()
