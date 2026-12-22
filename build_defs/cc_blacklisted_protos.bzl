# Protocol Buffers - Google's data interchange format
# Copyright 2026 Google LLC
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

""" The generated C++ code for these protos is checked in and built into protobuf's
own libraries. `cc_proto_library` doesn't generate code for these protos.
"""

CC_BLACKLISTED_PROTOS = [
    "//:compiler_plugin_proto",
    "//:cpp_features_proto",
    "//:cpp_file_options_proto",
    "//:descriptor_proto",
    "//:json_enumvalue_options_proto",
]
