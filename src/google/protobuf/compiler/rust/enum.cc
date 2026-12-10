// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "google/protobuf/compiler/rust/enum.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/container/flat_hash_set.h"
#include "absl/log/absl_check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_join.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "google/protobuf/compiler/cpp/names.h"
#include "google/protobuf/compiler/rust/context.h"
#include "google/protobuf/compiler/rust/naming.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/io/printer.h"
#include "upb/reflection/def.hpp"

namespace google {
namespace protobuf {
namespace compiler {
namespace rust {

namespace {
using Sub = ::google::protobuf::io::Printer::Sub;

// Constructs input for `EnumValues` from an enum descriptor.
std::vector<EnumValueInput> EnumValuesInput(const EnumDescriptor& desc) {
  std::vector<EnumValueInput> result;
  result.reserve(static_cast<size_t>(desc.value_count()));

  for (int i = 0; i < desc.value_count(); ++i) {
    result.emplace_back(EnumValueInput{desc.value(i)->name(),
                                       desc.value(i)->number(), desc.value(i)});
  }

  return result;
}

// Whether the generated enum gets `name()`, `from_name()` and `EnumValueNames`.
// As with `HasReflectionSupport()` in message.cc, they are omitted for
// `optimize_for = LITE_RUNTIME` files and under `force_lite_runtime`, so that
// Lite and mobile builds don't embed the value names and code that needs them
// fails to compile there.
bool HasEnumValueNames(Context& ctx, const EnumDescriptor& desc) {
  return !ctx.opts().force_lite_runtime &&
         desc.file()->options().optimize_for() != FileOptions::LITE_RUNTIME;
}

void TypeConversions(Context& ctx, const EnumDescriptor& desc) {
  if (ctx.is_cpp()) {
    ctx.Emit(
        R"rs(
          impl $pbr$::CppMapTypeConversions for $name$ {
              fn get_prototype() -> $pbr$::FfiMapValue {
                  Self::to_map_value(Self::default())
              }

              fn to_map_value(self) -> $pbr$::FfiMapValue {
                  $pbr$::FfiMapValue::make_u32(self.inner as u32)
              }

              unsafe fn from_map_value<'a>(value: $pbr$::FfiMapValue) -> $pb$::View<'a, Self> {
                  debug_assert_eq!(value.tag, $pbr$::FfiMapValueTag::U32);
                  Self { inner: unsafe { value.val.u as i32 } }
              }
          }
          )rs");
  }
  ctx.Emit(R"rs(
        impl $pbi$::EntityType for $name$ {
            type Tag = $pbi$::entity_tag::EnumTag;
        }
        )rs");
}

void MiniTable(Context& ctx, const EnumDescriptor& desc,
               upb::EnumDefPtr upb_enum) {
  if (ctx.is_cpp() || !desc.is_closed()) {
    return;
  }
  std::string mini_descriptor = upb_enum.MiniDescriptorEncode();
  ctx.Emit({{"mini_descriptor", mini_descriptor},
            {"mini_descriptor_length", mini_descriptor.size()}},
           R"rs(
    unsafe impl $pbr$::AssociatedMiniTableEnum for $name$ {
      fn mini_table() -> $pbr$::MiniTableEnumPtr {
        static MINI_TABLE: $std$::sync::OnceLock<$pbr$::MiniTableEnumInitPtr> =
            $std$::sync::OnceLock::new();
        MINI_TABLE.get_or_init(|| unsafe {
          $pbr$::MiniTableEnumInitPtr(
              $pbr$::build_enum_mini_table("$mini_descriptor$"))
        }).0
      }
    }
  )rs");
}

}  // namespace

std::vector<RustEnumValue> EnumValues(absl::string_view enum_name,
                                      absl::Span<const EnumValueInput> values) {
  MultiCasePrefixStripper stripper(enum_name);

  // `numbers_seen_by_base_name` tracks the distinct enum numbers emitted for
  // each normalized base name.
  absl::flat_hash_map<std::string, absl::flat_hash_set<int32_t>>
      numbers_seen_by_base_name;
  // `seen_by_number` maps each enum number to its canonical `RustEnumValue` in
  // `result`.
  absl::flat_hash_map<int32_t, RustEnumValue*> seen_by_number;
  std::vector<RustEnumValue> result;
  // The below code depends on pointer stability of elements in `result`;
  // this reserve must not be too low.
  result.reserve(values.size());
  numbers_seen_by_base_name.reserve(values.size());
  seen_by_number.reserve(values.size());

  for (const EnumValueInput& value : values) {
    int32_t number = value.number;
    std::string base_name = EnumValueRsBaseName(stripper, value.name);

    // `numbers_seen` tracks the distinct enum numbers emitted for this base
    // name so far.
    absl::flat_hash_set<int32_t>& numbers_seen =
        numbers_seen_by_base_name[base_name];

    // Look up and insert the enum number into the set for this base name. If
    // the enum number was already present, it is a same-base-name alias; skip
    // it.
    if (!numbers_seen.insert(number).second) {
      continue;
    }

    // Determine the Rust constant name for this enum value.
    std::string value_name;
    if (numbers_seen.size() == 1) {
      // First time this base name is seen; use it without disambiguation.
      value_name = RsSafeName(base_name);
    } else {
      // Multiple values share this base name; append the number to
      // disambiguate.
      value_name = DisambiguateEnumValueRsName(base_name, number);
    }

    // Now that the Rust constant name is determined uniquely, do a reverse
    // lookup by number to see if it is an alias of a different base name.
    auto [it, inserted] = seen_by_number.try_emplace(number);
    if (inserted) {
      // This is the first enum value with this number; this name is canonical.
      result.push_back(
          RustEnumValue{std::move(value_name), value.desc, number});
      it->second = &result.back();
    } else {
      // This number was seen; this name is a different-base-name alias.
      it->second->aliases.emplace_back(std::move(value_name), value.desc);
    }
  }
  return result;
}

void GenerateEnumDefinition(Context& ctx, const EnumDescriptor& desc,
                            upb::EnumDefPtr upb_enum) {
  std::string name = EnumRsName(desc);
  ABSL_CHECK(desc.value_count() > 0);
  std::vector<RustEnumValue> values =
      EnumValues(desc.name(), EnumValuesInput(desc));
  ABSL_CHECK(!values.empty());

  ctx.Emit(
      {
          {"name", name},
          Sub("definition_name", name).AnnotatedAs(&desc),
          {"variants",
           [&] {
             for (const auto& value : values) {
               std::string number_str = absl::StrCat(value.number);
               // TODO: Replace with open enum variants when stable
               ctx.Emit(
                   {Sub("variant_name", value.name).AnnotatedAs(value.desc),
                    {"number", number_str}},
                   R"rs(
                    pub const $variant_name$: $name$ = Self { inner: $number$ };
                    )rs");
               for (const auto& [alias, alias_desc] : value.aliases) {
                 ctx.Emit({Sub("alias_name", alias).AnnotatedAs(alias_desc),
                           {"number", number_str}},
                          R"rs(
                            pub const $alias_name$: $name$ = Self { inner: $number$ };
                            )rs");
               }
             }
           }},
          {"constant_name_fn",
           [&] {
             ctx.Emit({{"name_cases",
                        [&] {
                          for (const auto& value : values) {
                            std::string number_str = absl::StrCat(value.number);
                            ctx.Emit({{"variant_name", value.name},
                                      {"number", number_str}},
                                     R"rs(
                              $number$ => "$variant_name$",
                            )rs");
                          }
                        }}},
                      R"rs(
                fn constant_name(&self) -> $Option$<&'static str> {
                  #[allow(unreachable_patterns)] // In the case of aliases, just emit them all and let the first one match.
                  Some(match self.inner {
                    $name_cases$
                    _ => return None
                  })
                }
              )rs");
           }},
          {"proto_name_fns",
           [&] {
             if (!HasEnumValueNames(ctx, desc)) return;
             // Uses the names as written in the .proto file, including
             // aliases, rather than the Rust constant names.
             auto name_cases = [&] {
               for (int i = 0; i < desc.value_count(); ++i) {
                 ctx.Emit({{"proto_name", desc.value(i)->name()},
                           {"number", absl::StrCat(desc.value(i)->number())}},
                          R"rs(
                   $number$ => "$proto_name$",
                 )rs");
               }
             };
             // The table `from_name()` binary-searches: every name, including
             // aliases, with its number, sorted at codegen time. `std::string`
             // compares bytes as unsigned, as Rust's `str` does.
             std::vector<std::pair<std::string, int>> names_by_name;
             names_by_name.reserve(static_cast<size_t>(desc.value_count()));
             for (int i = 0; i < desc.value_count(); ++i) {
               names_by_name.emplace_back(desc.value(i)->name(),
                                          desc.value(i)->number());
             }
             std::sort(names_by_name.begin(), names_by_name.end());
             auto names_by_name_entries = [&] {
               for (const auto& [proto_name, number] : names_by_name) {
                 ctx.Emit({{"proto_name", proto_name},
                           {"number", absl::StrCat(number)}},
                          R"rs(
                   ("$proto_name$", $number$),
                 )rs");
               }
             };
             ctx.Emit({{"name_cases", name_cases},
                       {"names_by_name_entries", names_by_name_entries}},
                      R"rs(
                /// Returns the name of this value as written in the .proto
                /// file (e.g. `"FOO_BAR"`), or `None` for a number that has
                /// no declared value.
                ///
                /// If several names share this number (`allow_alias`), returns
                /// the first one declared.
                pub const fn name(self) -> $Option$<&'static str> {
                  #[allow(unreachable_patterns)] // Aliases: the first declared name matches.
                  Some(match self.inner {
                    $name_cases$
                    _ => return None
                  })
                }

                /// Returns the value with the given name as written in the
                /// .proto file (e.g. `"FOO_BAR"`), or `None` if no value has
                /// that name. Accepts every alias.
                pub fn from_name(name: &str) -> $Option$<Self> {
                  // Sorted by name, for a binary search.
                  const NAMES_BY_NAME: &[(&str, i32)] = &[
                    $names_by_name_entries$
                  ];
                  $pbi$::enum_value_from_name(NAMES_BY_NAME, name)
                    .map(|inner| Self { inner })
                }
              )rs");
           }},
          {"enum_value_names_impl",
           [&] {
             if (!HasEnumValueNames(ctx, desc)) return;
             ctx.Emit(R"rs(
               impl $pbi$::EnumValueNames for $name$ {
                 fn name(self) -> $Option$<&'static str> {
                   // The inherent `const fn`, which takes precedence over this
                   // method.
                   $name$::name(self)
                 }

                 fn from_name(name: &str) -> $Option$<Self> {
                   $name$::from_name(name)
                 }
               }
             )rs");
           }},
          // The default value of an enum is the first listed value.
          // The compiler checks that this is equal to 0 for open enums.
          {"default_int_value", absl::StrCat(desc.value(0)->number())},
          {"known_values_pattern",
           // TODO: Check validity in UPB/C++.
           absl::StrJoin(values, "|",
                         [](std::string* o, const RustEnumValue& val) {
                           absl::StrAppend(o, val.number);
                         })},
          {"impl_from_i32",
           [&] {
             if (desc.is_closed()) {
               ctx.Emit(R"rs(
              impl $std$::convert::TryFrom<i32> for $name$ {
                type Error = $pb$::UnknownEnumValue<Self>;

                fn try_from(val: i32) -> $Result$<$name$, Self::Error> {
                  if <Self as $pbi$::Enum>::is_known(val) {
                    Ok(Self { inner: val })
                  } else {
                    Err($pb$::UnknownEnumValue::new($pbi$::Private, val))
                  }
                }
              }
            )rs");
             } else {
               ctx.Emit(R"rs(
              impl $std$::convert::From<i32> for $name$ {
                fn from(val: i32) -> $name$ {
                  Self { inner: val }
                }
              }
            )rs");
             }
           }},
          {"type_conversions_impl", [&] { TypeConversions(ctx, desc); }},
          {"mini_table", [&] { MiniTable(ctx, desc, upb_enum); }},
      },
      R"rs(
      #[repr(transparent)]
      #[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
      pub struct $definition_name$ {
        inner: i32,
      }

      #[allow(non_upper_case_globals)]
      impl $name$ {
        $variants$

        $constant_name_fn$

        $proto_name_fns$

        /// Returns the numeric value of this enum value, as declared in the
        /// .proto file.
        ///
        /// Unlike the `Into<i32>` impl, this is a `const fn`, so it can be
        /// used to initialize constants and statics.
        pub const fn number(self) -> i32 {
          self.inner
        }
      }

      impl $std$::convert::From<$name$> for i32 {
        fn from(val: $name$) -> i32 {
          val.inner
        }
      }

      $impl_from_i32$

      impl $std$::default::Default for $name$ {
        fn default() -> Self {
          Self { inner: $default_int_value$ }
        }
      }

      impl $std$::fmt::Debug for $name$ {
        fn fmt(&self, f: &mut $std$::fmt::Formatter<'_>) -> $std$::fmt::Result {
          if let Some(constant_name) = self.constant_name() {
            write!(f, "$name$::{}", constant_name)
          } else {
            write!(f, "$name$::from({})", self.inner)
          }
        }
      }

      impl $pb$::IntoProxied<i32> for $name$ {
        fn into_proxied(self, _: $pbi$::Private) -> i32 {
          self.inner
        }
      }

      impl $pbi$::SealedInternal for $name$ {}

      impl $pb$::Proxied for $name$ {
        type View<'a> = $name$;
      }

      impl $pb$::AsView for $name$ {
        type Proxied = $name$;

        fn as_view(&self) -> $name$ {
          *self
        }
      }

      impl<'msg> $pb$::IntoView<'msg> for $name$ {
        fn into_view<'shorter>(self) -> $name$ where 'msg: 'shorter {
          self
        }
      }

      // SAFETY: this is an enum type
      unsafe impl $pbi$::Enum for $name$ {
        const NAME: &'static str = "$name$";

        fn is_known(value: i32) -> bool {
          matches!(value, $known_values_pattern$)
        }
      }

      $enum_value_names_impl$

      $type_conversions_impl$

      $mini_table$
      )rs");

  if (ctx.is_cpp()) {
    ctx.Emit(
        {
            {"name", name},
        },
        R"rs(
      unsafe impl $pb$::Singular for $name$ {
        fn repeated_new(_private: $pbi$::Private) -> $pb$::Repeated<Self> {
          $pbr$::new_enum_repeated()
        }

        unsafe fn repeated_free(_private: $pbi$::Private, f: &mut $pb$::Repeated<Self>) {
          unsafe { $pbr$::free_enum_repeated(f) }
        }

        fn repeated_len(_private: $pbi$::Private, r: $pb$::View<$pb$::Repeated<Self>>) -> usize {
          $pbr$::cast_enum_repeated_view(r).len()
        }

        fn repeated_push(_private: $pbi$::Private, r: $pb$::Mut<$pb$::Repeated<Self>>, val: impl $pb$::IntoProxied<$name$>) {
          $pbr$::cast_enum_repeated_mut(r).push(val.into_proxied($pbi$::Private))
        }

        fn repeated_clear(_private: $pbi$::Private, r: $pb$::Mut<$pb$::Repeated<Self>>) {
          $pbr$::cast_enum_repeated_mut(r).clear()
        }

        fn repeated_truncate(
            _private: $pbi$::Private,
            r: $pb$::Mut<$pb$::Repeated<Self>>,
            new_len: usize,
        ) {
          $pbr$::cast_enum_repeated_mut(r).truncate(new_len)
        }

        unsafe fn repeated_get_unchecked(
            _private: $pbi$::Private,
            r: $pb$::View<$pb$::Repeated<Self>>,
            index: usize,
        ) -> $pb$::View<$name$> {
          // SAFETY: In-bounds as promised by the caller.
          unsafe {
            $pbr$::cast_enum_repeated_view(r)
              .get_unchecked(index)
              .try_into()
              .unwrap_unchecked()
          }
        }

        unsafe fn repeated_set_unchecked(
            _private: $pbi$::Private,
            r: $pb$::Mut<$pb$::Repeated<Self>>,
            index: usize,
            val: impl $pb$::IntoProxied<$name$>,
        ) {
          // SAFETY: In-bounds as promised by the caller.
          unsafe {
            $pbr$::cast_enum_repeated_mut(r)
              .set_unchecked(index, val.into_proxied($pbi$::Private))
          }
        }

        fn repeated_copy_from(
            _private: $pbi$::Private,
            src: $pb$::View<$pb$::Repeated<Self>>,
            dest: $pb$::Mut<$pb$::Repeated<Self>>,
        ) {
          $pbr$::cast_enum_repeated_mut(dest)
            .copy_from($pbr$::cast_enum_repeated_view(src))
        }

        fn repeated_reserve(
            _private: $pbi$::Private,
            r: $pb$::Mut<$pb$::Repeated<Self>>,
            additional: usize,
        ) {
            // SAFETY:
            // - `f.as_raw()` is valid.
            $pbr$::reserve_enum_repeated_mut(r, additional);
        }
      }
        )rs");
  }
}

}  // namespace rust
}  // namespace compiler
}  // namespace protobuf
}  // namespace google
