// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#ifndef PYPB_MESSAGE_H__
#define PYPB_MESSAGE_H__

// clang-format off
#include "Python.h"
// clang-format on
#include <stdbool.h>

#include "python/protobuf.h"
#include "upb/reflection/message.h"

// Removes the wrapper object `subobj` for field `f` from the unset subobject
// cache, provided that `subobj` matches the cached entry.
void PyUpb_Message_CacheDelete(PyObject* _self, const upb_FieldDef* f,
                               PyObject* subobj);

// Sets the field value for `f` to `subobj`, evicting `py_subobj` from the
// "unset subobject" cache now that real data exists for it. The caller must
// also update `py_subobj` to point to `subobj`.
bool PyUpb_Message_SetConcreteSubobj(PyObject* _self, const upb_FieldDef* f,
                                     upb_MessageValue subobj,
                                     PyObject* py_subobj);

// Gets a Python wrapper object for message `u_msg` of type `m`, returning a
// cached wrapper if one was previously created.  If a new object is created,
// it will reference `arena`, which must own `u_msg`.
PyObject* PyUpb_Message_Get(PyObject* pool, upb_Message* u_msg,
                            const upb_MessageDef* m, PyObject* arena);

// Like PyUpb_Message_Get(), but takes the message class `cls` (borrowed)
// instead of looking it up in the pool.
PyObject* PyUpb_Message_GetWithClass(PyObject* cls, upb_Message* u_msg,
                                     PyObject* arena);

// Verifies that a Python object is a message.  Sets a TypeError exception and
// returns false on failure.
bool PyUpb_Message_Verify(PyObject* self);

// Gets the upb_Message* for this message object if the message is reified.
// Otherwise returns NULL.
upb_Message* PyUpb_Message_GetIfReified(PyObject* _self);

// Returns the `PyUpb_DescriptorPool` for a given Message instance or class.
PyObject* PyUpb_Message_GetPool(PyObject* self);
PyObject* PyUpb_MessageClass_GetPool(PyObject* cls);

// Returns the module state for a given Message instance (via its arena; cheap
// and always valid while `self` is alive).
PyUpb_ModuleState* PyUpb_Message_GetModuleState(PyObject* self);

// Returns the Python class (PyTypeObject*) for sub-message field `f` of
// `parent`.
PyObject* PyUpb_MessageMeta_GetSubClass(PyObject* parent,
                                        const upb_FieldDef* f);

// Returns a new reference to the Python class for sub-message field `f` of
// message class `cls`. This is cached on `cls`, so it is cheap after the first
// call for a given field.
PyObject* PyUpb_MessageMeta_GetFieldClass(PyObject* cls, const upb_FieldDef* f);

// Returns the `upb_MessageDef` for a given Message.
const upb_MessageDef* PyUpb_Message_GetMsgdef(PyObject* self);

// Functions that match the corresponding methods on the message object.
PyObject* PyUpb_Message_MergeFrom(PyObject* self, PyObject* arg);
PyObject* PyUpb_Message_MergeFromString(PyObject* self, PyObject* arg);
PyObject* PyUpb_Message_SerializeToString(PyObject* self, PyObject* args,
                                          PyObject* kwargs);
PyObject* PyUpb_Message_SerializePartialToString(PyObject* self, PyObject* args,
                                                 PyObject* kwargs);

// Sets fields of the message according to the attribuges in `kwargs`.
int PyUpb_Message_InitAttributes(PyObject* _self, PyObject* args,
                                 PyObject* kwargs);

// Checks that `key` is a field descriptor for an extension type, and that the
// extendee is this message.  Otherwise returns NULL and sets a KeyError.
const upb_FieldDef* PyUpb_Message_GetExtensionDef(PyObject* _self,
                                                  PyObject* key);

// Clears the given field in this message.
bool PyUpb_Message_DoClearField(PyObject* _self, const upb_FieldDef* f);

// Removes the extension wrapper only if it is still the cached instance.
void PyUpb_Message_ClearExtensionDict(PyObject* _self, PyObject* wrapper);

// Implements the equivalent of getattr(msg, field), once `field` has
// already been resolved to a `upb_FieldDef*`.
PyObject* PyUpb_Message_GetFieldValue(PyObject* _self,
                                      const upb_FieldDef* field);

// Implements the equivalent of setattr(msg, field, value), once `field` has
// already been resolved to a `upb_FieldDef*`.
int PyUpb_Message_SetFieldValue(PyObject* _self, const upb_FieldDef* field,
                                PyObject* value, PyObject* exc);

// Creates message meta class.
PyObject* PyUpb_MessageMeta_DoCreateClass(PyObject* py_descriptor,
                                          PyObject* name, PyObject* dict);

// Returns the version associated with this message.  The version will be
// incremented when the message changes.
int PyUpb_Message_GetVersion(PyObject* _self);

// Returns true if the message or any of its parents is frozen.
bool PyUpb_Message_IsFrozen(PyObject* self);

// Returns the nearest reified ancestor's `upb_Message*` (walking stub parents
// if `_self` is an unset stub).
const upb_Message* PyUpb_Message_GetReifiedAncestor(PyObject* _self);

// Returns true if `target` (a `upb_Map*` when `target_is_map` is true, else a
// `upb_Message*`) equals `msg` or is reachable within `msg` (`m`).
bool PyUpb_Message_ContainsSubobj(const upb_Message* msg,
                                  const upb_MessageDef* m,
                                  const upb_DefPool* symtab, const void* target,
                                  bool target_is_map);

// Module-level init.
bool PyUpb_InitMessage(PyObject* m);

#endif  // PYPB_MESSAGE_H__
