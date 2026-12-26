// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef PYUPB_DESCRIPTOR_POOL_H__
#define PYUPB_DESCRIPTOR_POOL_H__

// clang-format off
#include "Python.h"
// clang-format on
#include <stdbool.h>

#include "protobuf.h"

// Given a Python DescriptorPool, returns the underlying symtab.
upb_DefPool* PyUpb_DescriptorPool_GetSymtab(PyObject* pool);

// Returns the extension module that created `pool` (borrowed reference).
PyObject* PyUpb_DescriptorPool_GetModule(PyObject* pool);

// Returns the state of the module that created `pool` (cheap, always valid
// while `pool` is alive).
PyUpb_ModuleState* PyUpb_DescriptorPool_GetModuleState(PyObject* pool);

bool PyUpb_DescriptorPool_CacheAdd(PyObject* pool, const void* key,
                                   PyObject** py_obj);
// Pins a newly created MessageMeta class strongly in `pool` and registers it in
// `pool`'s cache. If another thread registered a class for `key` first,
// `*py_obj` is DECREF'd and replaced with the existing class.
bool PyUpb_DescriptorPool_AddClass(PyObject* pool, const void* key,
                                   PyObject** py_obj);
PyObject* PyUpb_DescriptorPool_CacheGet(PyObject* pool, const void* key);
bool PyUpb_DescriptorPool_CacheEraseIfEqual(PyObject* pool, const void* key,
                                            PyObject* obj);

// Module-level init.
bool PyUpb_InitDescriptorPool(PyObject* m);

#endif  // PYUPB_DESCRIPTOR_POOL_H__
