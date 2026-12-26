// Protocol Buffers - Google's data interchange format
// Copyright 2023 Google LLC.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

#include "python/descriptor_pool.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "google/protobuf/descriptor.upbdefs.h"
#include "python/convert.h"
#include "python/descriptor.h"
#include "python/free_threading/weak_map.h"
#include "python/message.h"
#include "python/protobuf.h"
#include "python/python_api.h"
#include "upb/base/status.h"
#include "upb/base/string_view.h"
#include "upb/base/upcast.h"
#include "upb/mem/arena.h"
#include "upb/message/compare.h"
#include "upb/mini_table/extension_registry.h"
#include "upb/mini_table/message.h"
#include "upb/reflection/def.h"
#include "upb/util/def_to_proto.h"

// -----------------------------------------------------------------------------
// DescriptorPool
// -----------------------------------------------------------------------------

typedef struct {
  // clang-format off
  PyObject_HEAD
  upb_DefPool* symtab;
  // clang-format on
  PyObject* db;  // The DescriptorDatabase underlying this pool.  May be NULL.
  PyUpb_WeakMap* obj_cache;
  // Strong references to all MessageMeta classes created in this pool (a
  // PySet). Keeping classes alive for the lifetime of the pool prevents
  // cyclic-GC teardown of a class while its pool is still live.
  PyObject* classes;
  // The module that created this pool, and its state. We own a ref on `module`,
  // which keeps `state` alive for the lifetime of the pool.
  PyObject* module;
  PyUpb_ModuleState* state;
} PyUpb_DescriptorPool;

static PyObject* PyUpb_DescriptorPool_AsPyObj(PyUpb_DescriptorPool* pool) {
  return pool ? &pool->ob_base : NULL;
}

static const upb_MessageDef* PyUpb_DescriptorPool_GetFileProtoDef(
    PyUpb_ModuleState* s) {
  if (!s->c_descriptor_symtab) {
    s->c_descriptor_symtab = upb_DefPool_New();
  }
  return google_protobuf_FileDescriptorProto_getmsgdef(s->c_descriptor_symtab);
}

static PyObject* PyUpb_DescriptorPool_DoCreateWithCache(
    PyObject* module, PyTypeObject* type, PyObject* db,
    PyUpb_WeakMap* obj_cache) {
  PyUpb_DescriptorPool* pool = (void*)PyType_GenericAlloc(type, 0);
  if (!pool) goto err;
  pool->module = module;
  Py_INCREF(pool->module);
  pool->state = PyUpb_ModuleState_GetFromModule(module);
  pool->symtab = upb_DefPool_New();
  if (!pool->symtab) {
    PyErr_SetNone(PyExc_MemoryError);
    goto err;
  }
  pool->db = db;
  Py_XINCREF(pool->db);
  pool->obj_cache = PyUpb_WeakMap_New();
  if (!pool->obj_cache) {
    PyErr_SetNone(PyExc_MemoryError);
    goto err;
  }
  pool->classes = PySet_New(NULL);
  if (!pool->classes) goto err;
  PyObject* self_obj = &pool->ob_base;
  if (obj_cache) {
    if (!PyUpb_WeakMap_Add(obj_cache, pool->symtab, &self_obj)) {
      goto err;
    }
  }
  return self_obj;
err:
  Py_XDECREF(PyUpb_DescriptorPool_AsPyObj(pool));
  return NULL;
}

static PyObject* PyUpb_DescriptorPool_DoCreate(PyTypeObject* type,
                                               PyObject* db) {
  PyObject* module = PyType_GetModule(type);
  if (!module) return NULL;
  PyUpb_ModuleState* state = PyUpb_ModuleState_GetFromModule(module);
  return PyUpb_DescriptorPool_DoCreateWithCache(module, type, db,
                                                state->obj_cache);
}

upb_DefPool* PyUpb_DescriptorPool_GetSymtab(PyObject* pool) {
  return ((PyUpb_DescriptorPool*)pool)->symtab;
}

PyObject* PyUpb_DescriptorPool_GetModule(PyObject* pool) {
  return ((PyUpb_DescriptorPool*)pool)->module;
}

PyUpb_ModuleState* PyUpb_DescriptorPool_GetModuleState(PyObject* pool) {
  return ((PyUpb_DescriptorPool*)pool)->state;
}

static int PyUpb_DescriptorPool_Traverse(PyObject* _self, visitproc visit,
                                         void* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  Py_VISIT(Py_TYPE(_self));
  Py_VISIT(self->db);
  Py_VISIT(self->classes);
  // We deliberately don't clear `module` in tp_clear (it must stay valid until
  // dealloc, because `state` points into it), but we report the edge so that
  // the GC can see the cycle module -> module dict -> default_pool -> module
  // and break it by clearing the module's dict.
  Py_VISIT(self->module);
  return 0;
}

static int PyUpb_DescriptorPool_Clear(PyObject* _self) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  Py_CLEAR(self->db);
  Py_CLEAR(self->classes);
  return 0;
}

static void PyUpb_DescriptorPool_Dealloc(PyObject* _self) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  PyObject_GC_UnTrack(self);
#if PYUPB_MIN_PY_VERSION_HEX >= 0x030C0000
  PyObject_ClearWeakRefs(_self);
#endif
  PyUpb_DescriptorPool_Clear(_self);
  // `symtab` may be NULL if creation failed on OOM before inserting into
  // `obj_cache`.
  PyObject* module = self->module;
  if (module && self->symtab && self->state->obj_cache) {
    PyUpb_WeakMap_EraseIfEqual(self->state->obj_cache, self->symtab,
                               &self->ob_base);
  }
  PyUpb_WeakMap_Free(self->obj_cache);
  upb_DefPool_Free(self->symtab);
  PyUpb_Dealloc(self);
  // Release the module last, since `self->state` points into it.
  Py_XDECREF(module);
}

bool PyUpb_DescriptorPool_CacheAdd(PyObject* pool, const void* key,
                                   PyObject** py_obj) {
  PyUpb_DescriptorPool* pool_obj = (PyUpb_DescriptorPool*)pool;
  return PyUpb_WeakMap_Add(pool_obj->obj_cache, key, py_obj);
}

bool PyUpb_DescriptorPool_AddClass(PyObject* pool, const void* key,
                                   PyObject** py_obj) {
  PyUpb_DescriptorPool* pool_obj = (PyUpb_DescriptorPool*)pool;
  if (!pool_obj->classes) {
    PyErr_SetString(PyExc_RuntimeError, "DescriptorPool has been cleared");
    return false;
  }
  // Pin `*py_obj` in `pool->classes` before publishing to `pool->obj_cache` so
  // no other thread can observe an unpinned class from `obj_cache`.
  PyObject* candidate = *py_obj;
  Py_INCREF(candidate);
  if (PySet_Add(pool_obj->classes, candidate) < 0) {
    Py_DECREF(candidate);
    return false;
  }
  if (!PyUpb_WeakMap_Add(pool_obj->obj_cache, key, py_obj)) {
    PyObject *exc_type, *exc_val, *exc_tb;
    PyErr_Fetch(&exc_type, &exc_val, &exc_tb);
    if (PySet_Discard(pool_obj->classes, candidate) < 0) {
      PyErr_Clear();
    }
    PyErr_Restore(exc_type, exc_val, exc_tb);
    Py_DECREF(candidate);
    return false;
  }
  if (*py_obj != candidate) {
    // Another thread won the race and already pinned `*py_obj`; unpin our
    // losing duplicate.
    if (PySet_Discard(pool_obj->classes, candidate) < 0) {
      PyErr_Clear();
    }
  }
  Py_DECREF(candidate);
  return true;
}

PyObject* PyUpb_DescriptorPool_CacheGet(PyObject* pool, const void* key) {
  PyUpb_DescriptorPool* pool_obj = (PyUpb_DescriptorPool*)pool;
  return PyUpb_WeakMap_Get(pool_obj->obj_cache, key);
}

bool PyUpb_DescriptorPool_CacheEraseIfEqual(PyObject* pool, const void* key,
                                            PyObject* obj) {
  PyUpb_DescriptorPool* pool_obj = (PyUpb_DescriptorPool*)pool;
  return PyUpb_WeakMap_EraseIfEqual(pool_obj->obj_cache, key, obj);
}

/*
 * DescriptorPool.__new__()
 *
 * Implements:
 *   DescriptorPool(descriptor_db=None)
 */
static PyObject* PyUpb_DescriptorPool_New(PyTypeObject* type, PyObject* args,
                                          PyObject* kwargs) {
  char* kwlist[] = {"descriptor_db", 0};
  PyObject* db = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|O", kwlist, &db)) {
    return NULL;
  }

  if (db == Py_None) db = NULL;
  return PyUpb_DescriptorPool_DoCreate(type, db);
}

#define PYUPB_MAX_DEPENDENCY_DEPTH 100

typedef struct PyUpb_PendingFile {
  upb_StringView name;
  upb_StringView requested_name;  // {NULL, 0} if not loaded by filename.
  const struct PyUpb_PendingFile* prev;
} PyUpb_PendingFile;

static bool PyUpb_DescriptorPool_IsPending(const PyUpb_PendingFile* pending,
                                           upb_StringView name) {
  for (; pending != NULL; pending = pending->prev) {
    if (upb_StringView_IsEqual(pending->name, name)) return true;
    if (pending->requested_name.data != NULL &&
        upb_StringView_IsEqual(pending->requested_name, name)) {
      return true;
    }
  }
  return false;
}

static bool PyUpb_DescriptorPool_GetStrView(PyObject* obj,
                                            upb_StringView* out) {
  if (PyUnicode_Check(obj)) {
    Py_ssize_t size = 0;
    const char* data = PyUnicode_AsUTF8AndSize(obj, &size);
    if (!data) return false;
    *out = upb_StringView_FromDataAndSize(data, (size_t)size);
    return true;
  } else if (PyBytes_Check(obj)) {
    char* data = NULL;
    Py_ssize_t size = 0;
    if (PyBytes_AsStringAndSize(obj, &data, &size) < 0) return false;
    *out = upb_StringView_FromDataAndSize(data, (size_t)size);
    return true;
  }
  PyErr_Format(PyExc_TypeError, "Expected string: %S", obj);
  return false;
}

static PyObject* PyUpb_DescriptorPool_DoAdd(PyObject* _self,
                                            PyObject* file_desc, int depth,
                                            const PyUpb_PendingFile* pending,
                                            upb_StringView requested_name);

static bool PyUpb_DescriptorPool_TryLoadFileProto(
    PyUpb_DescriptorPool* self, PyObject* proto, int depth,
    const PyUpb_PendingFile* pending, upb_StringView requested_name) {
  if (proto == NULL) {
    if (PyErr_ExceptionMatches(PyExc_KeyError)) {
      // Expected error: item was simply not found.
      PyErr_Clear();
      return true;  // We didn't accomplish our goal, but we didn't error out.
    }
    return false;
  }
  if (proto == Py_None) return true;
  PyObject* ret = PyUpb_DescriptorPool_DoAdd((PyObject*)self, proto, depth,
                                             pending, requested_name);
  bool ok = ret != NULL;
  Py_XDECREF(ret);
  return ok;
}

static bool PyUpb_DescriptorPool_TryLoadSymbol(PyUpb_DescriptorPool* self,
                                               PyObject* sym) {
  if (!self->db) return false;
  if (Py_EnterRecursiveCall(" while loading protobuf descriptors")) {
    return false;
  }
  PyObject* file_proto =
      PyObject_CallMethod(self->db, "FindFileContainingSymbol", "O", sym);
  bool ret = PyUpb_DescriptorPool_TryLoadFileProto(
      self, file_proto, 0, NULL, upb_StringView_FromDataAndSize(NULL, 0));
  Py_XDECREF(file_proto);
  Py_LeaveRecursiveCall();
  return ret;
}

static bool PyUpb_DescriptorPool_ShouldIgnoreDbExtensionError(void) {
  return PyErr_ExceptionMatches(PyExc_Exception) &&
         !PyErr_ExceptionMatches(PyExc_RecursionError) &&
         !PyErr_ExceptionMatches(PyExc_MemoryError) &&
         !PyErr_ExceptionMatches(PyExc_TypeError);
}

static bool PyUpb_DescriptorPool_TryLoadFilename(
    PyUpb_DescriptorPool* self, PyObject* filename, int depth,
    const PyUpb_PendingFile* pending) {
  if (!self->db) return false;
  upb_StringView requested_name;
  if (!PyUpb_DescriptorPool_GetStrView(filename, &requested_name)) {
    return false;
  }
  if (PyUpb_DescriptorPool_IsPending(pending, requested_name)) {
    PyErr_Format(PyExc_KeyError,
                 "Couldn't build proto file into descriptor pool: "
                 "File recursively imports itself: %S",
                 filename);
    return false;
  }
  if (depth >= PYUPB_MAX_DEPENDENCY_DEPTH) {
    PyErr_Format(PyExc_TypeError,
                 "DescriptorPool dependency depth exceeds maximum of %d.",
                 PYUPB_MAX_DEPENDENCY_DEPTH);
    return false;
  }
  if (Py_EnterRecursiveCall(" while loading protobuf descriptors")) {
    return false;
  }
  PyObject* file_proto =
      PyObject_CallMethod(self->db, "FindFileByName", "O", filename);
  bool ret = PyUpb_DescriptorPool_TryLoadFileProto(self, file_proto, depth,
                                                   pending, requested_name);
  Py_XDECREF(file_proto);
  Py_LeaveRecursiveCall();
  return ret;
}

static bool PyUpb_DescriptorPool_TryLoadExtension(PyUpb_DescriptorPool* self,
                                                  const upb_MessageDef* m,
                                                  int32_t field_number) {
  if (!self->db) return false;
  if (Py_EnterRecursiveCall(" while loading protobuf descriptors")) {
    return false;
  }
  const char* full_name = upb_MessageDef_FullName(m);
  PyObject* py_name = PyUnicode_FromStringAndSize(full_name, strlen(full_name));
  if (!py_name) {
    Py_LeaveRecursiveCall();
    return false;
  }
  PyObject* py_descriptor = PyObject_CallMethod(
      self->db, "FindFileContainingExtension", "Oi", py_name, field_number);
  Py_DECREF(py_name);
  if (!py_descriptor) {
    if (PyUpb_DescriptorPool_ShouldIgnoreDbExtensionError()) {
      PyErr_Clear();
    }
    Py_LeaveRecursiveCall();
    return false;
  }
  bool ret = PyUpb_DescriptorPool_TryLoadFileProto(
      self, py_descriptor, 0, NULL, upb_StringView_FromDataAndSize(NULL, 0));
  Py_DECREF(py_descriptor);
  Py_LeaveRecursiveCall();
  return ret;
}

static bool PyUpb_DescriptorPool_TryLoadAllExtensions(
    PyUpb_DescriptorPool* self, const upb_MessageDef* m) {
  if (!self->db) return true;
  if (Py_EnterRecursiveCall(" while loading protobuf descriptors")) {
    return false;
  }
  const char* full_name = upb_MessageDef_FullName(m);
  PyObject* py_name = PyUnicode_FromStringAndSize(full_name, strlen(full_name));
  if (!py_name) {
    Py_LeaveRecursiveCall();
    return false;
  }
  PyObject* py_list =
      PyObject_CallMethod(self->db, "FindAllExtensionNumbers", "O", py_name);
  Py_DECREF(py_name);
  if (!py_list) {
    if (!PyUpb_DescriptorPool_ShouldIgnoreDbExtensionError()) {
      Py_LeaveRecursiveCall();
      return false;
    }
    PyErr_Clear();
    Py_LeaveRecursiveCall();
    return true;
  }
  Py_ssize_t size = PyList_Size(py_list);
  if (size == -1) {
    PyErr_Format(
        PyExc_RuntimeError,
        "FindAllExtensionNumbers() on fall back DB must return a list, not %S",
        py_list);
    PyErr_Print();
    Py_DECREF(py_list);
    Py_LeaveRecursiveCall();
    return true;
  }
  int64_t field_number;
  const upb_ExtensionRegistry* reg =
      upb_DefPool_ExtensionRegistry(self->symtab);
  const upb_MiniTable* t = upb_MessageDef_MiniTable(m);
  for (Py_ssize_t i = 0; i < size; ++i) {
    PyObject* item = PySequence_GetItem(py_list, i);
    field_number = PyLong_AsLong(item);
    Py_DECREF(item);
    if (!upb_ExtensionRegistry_Lookup(reg, t, field_number)) {
      if (!PyUpb_DescriptorPool_TryLoadExtension(self, m, field_number) &&
          PyErr_Occurred()) {
        Py_DECREF(py_list);
        Py_LeaveRecursiveCall();
        return false;
      }
    }
  }
  Py_DECREF(py_list);
  Py_LeaveRecursiveCall();
  return true;
}

bool PyUpb_DescriptorPool_CheckNoDatabase(PyObject* _self) { return true; }

static PyObject* PyUpb_DescriptorPool_SerializeFileProto(PyObject* file_desc) {
  if (!PyUpb_Message_Verify(file_desc)) return NULL;
  const upb_MessageDef* m = PyUpb_Message_GetMsgdef(file_desc);
  const char* file_proto_name =
      PYUPB_DESCRIPTOR_PROTO_PACKAGE ".FileDescriptorProto";
  if (strcmp(upb_MessageDef_FullName(m), file_proto_name) != 0) {
    return PyErr_Format(PyExc_TypeError, "Can only add FileDescriptorProto");
  }
  PyObject* subargs = PyTuple_New(0);
  if (!subargs) return NULL;
  PyObject* serialized =
      PyUpb_Message_SerializeToString(file_desc, subargs, NULL);
  Py_DECREF(subargs);
  return serialized;
}

static google_protobuf_FileDescriptorProto* PyUpb_DescriptorPool_ParseSerializedFile(
    PyObject* serialized_pb, upb_Arena* arena) {
  char* buf;
  Py_ssize_t size;
  if (PyBytes_AsStringAndSize(serialized_pb, &buf, &size) < 0) {
    return NULL;
  }

  google_protobuf_FileDescriptorProto* proto =
      google_protobuf_FileDescriptorProto_parse(buf, size, arena);
  if (!proto) {
    PyErr_SetString(PyExc_TypeError, "Couldn't parse file content!");
    return NULL;
  }

  upb_StringView name = google_protobuf_FileDescriptorProto_name(proto);
  if (!upb_StringView_IsEqual(
          name, upb_StringView_FromString("google/protobuf/descriptor.proto"))
  ) {
    // Ensure descriptor_pb2 is imported at AddSerializedFile time (matching
    // pure Python) so subsequent GetOptions()/GetFeatures() calls do not
    // trigger lazy imports at runtime.
    if (!PyUpb_ImportDescriptorModule()) return NULL;
  }
  return proto;
}

static bool PyUpb_DescriptorPool_FileEqualsExisting(
    PyUpb_DescriptorPool* self, const upb_FileDef* file,
    google_protobuf_FileDescriptorProto* proto, upb_Arena* arena, bool* equal) {
  google_protobuf_FileDescriptorProto* existing = upb_FileDef_ToProto(file, arena);
  if (!existing) {
    PyErr_SetNone(PyExc_MemoryError);
    return false;
  }
  const upb_MessageDef* m = PyUpb_DescriptorPool_GetFileProtoDef(self->state);
  const int options = kUpb_CompareOption_IncludeUnknownFields;
  *equal = upb_Message_IsEqualByDef(UPB_UPCAST(proto), UPB_UPCAST(existing), m,
                                    options);
  return true;
}

static bool PyUpb_DescriptorPool_LoadDependentFiles(
    PyUpb_DescriptorPool* self, google_protobuf_FileDescriptorProto* proto, int depth,
    const PyUpb_PendingFile* pending) {
  size_t n;
  const upb_StringView* deps = google_protobuf_FileDescriptorProto_dependency(proto, &n);
  for (size_t i = 0; i < n; i++) {
    const upb_FileDef* dep = upb_DefPool_FindFileByNameWithSize(
        self->symtab, deps[i].data, deps[i].size);
    if (!dep) {
      PyObject* filename =
          PyUnicode_FromStringAndSize(deps[i].data, deps[i].size);
      if (!filename) return false;
      bool ok =
          PyUpb_DescriptorPool_TryLoadFilename(self, filename, depth, pending);
      Py_DECREF(filename);
      if (!ok) return false;
    }
  }
  return true;
}

static PyObject* PyUpb_DescriptorPool_AddToSymtab(
    PyObject* _self, google_protobuf_FileDescriptorProto* proto) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  upb_Status status;
  upb_Status_Clear(&status);

  const upb_FileDef* filedef =
      upb_DefPool_AddFile(self->symtab, proto, &status);
  if (!filedef) {
    PyErr_Format(PyExc_TypeError,
                 "Couldn't build proto file into descriptor pool: %s",
                 upb_Status_ErrorMessage(&status));
    return NULL;
  }

  return PyUpb_FileDescriptor_Get(_self, filedef);
}

static PyObject* PyUpb_DescriptorPool_DoAddSerializedFile(
    PyObject* _self, PyObject* serialized_pb, int depth,
    const PyUpb_PendingFile* pending, upb_StringView requested_name) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  upb_Arena* arena = upb_Arena_New();
  if (!arena) PYUPB_RETURN_OOM;
  PyObject* result = NULL;

  google_protobuf_FileDescriptorProto* proto =
      PyUpb_DescriptorPool_ParseSerializedFile(serialized_pb, arena);
  if (!proto) goto done;

  upb_StringView name = google_protobuf_FileDescriptorProto_name(proto);
  const upb_FileDef* file =
      upb_DefPool_FindFileByNameWithSize(self->symtab, name.data, name.size);
  if (file) {
    // If the existing file is equal to the new file, then silently ignore the
    // duplicate add.
    bool equal = false;
    if (!PyUpb_DescriptorPool_FileEqualsExisting(self, file, proto, arena,
                                                 &equal)) {
      goto done;
    }
    if (equal) {
      result = PyUpb_FileDescriptor_Get(_self, file);
      goto done;
    }
  }

  if (self->db) {
    if (PyUpb_DescriptorPool_IsPending(pending, name)) {
      PyObject* py_name = PyUnicode_FromStringAndSize(name.data, name.size);
      if (py_name) {
        PyErr_Format(PyExc_KeyError,
                     "Couldn't build proto file into descriptor pool: "
                     "File recursively imports itself: %S",
                     py_name);
        Py_DECREF(py_name);
      }
      goto done;
    }
    PyUpb_PendingFile current = {name, requested_name, pending};
    if (!PyUpb_DescriptorPool_LoadDependentFiles(self, proto, depth + 1,
                                                 &current)) {
      goto done;
    }
  }

  result = PyUpb_DescriptorPool_AddToSymtab(_self, proto);

done:
  upb_Arena_Free(arena);
  return result;
}

static PyObject* PyUpb_DescriptorPool_DoAdd(PyObject* _self,
                                            PyObject* file_desc, int depth,
                                            const PyUpb_PendingFile* pending,
                                            upb_StringView requested_name) {
  PyObject* serialized = PyUpb_DescriptorPool_SerializeFileProto(file_desc);
  if (!serialized) return NULL;
  PyObject* ret = PyUpb_DescriptorPool_DoAddSerializedFile(
      _self, serialized, depth, pending, requested_name);
  Py_DECREF(serialized);
  return ret;
}

/*
 * PyUpb_DescriptorPool_AddSerializedFile()
 *
 * Implements:
 *   DescriptorPool.AddSerializedFile(self, serialized_file_descriptor)
 *
 * Adds the given serialized FileDescriptorProto to the pool.
 */
static PyObject* PyUpb_DescriptorPool_AddSerializedFile(
    PyObject* _self, PyObject* serialized_pb) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  if (self->db) {
    PyErr_SetString(
        PyExc_ValueError,
        "Cannot call AddSerializedFile on a DescriptorPool that uses a "
        "DescriptorDatabase. Add your file to the underlying database.");
    return NULL;
  }
  return PyUpb_DescriptorPool_DoAddSerializedFile(
      _self, serialized_pb, 0, NULL, upb_StringView_FromDataAndSize(NULL, 0));
}

static PyObject* PyUpb_DescriptorPool_Add(PyObject* _self,
                                          PyObject* file_desc) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  if (self->db) {
    PyErr_SetString(
        PyExc_ValueError,
        "Cannot call Add on a DescriptorPool that uses a DescriptorDatabase. "
        "Add your file to the underlying database.");
    return NULL;
  }
  return PyUpb_DescriptorPool_DoAdd(_self, file_desc, 0, NULL,
                                    upb_StringView_FromDataAndSize(NULL, 0));
}

static PyObject* PyUpb_DescriptorPool_SetFeatureSetDefaults(
    PyObject* _self, PyObject* defaults) {
  if (!PyUpb_Message_Verify(defaults)) {
    return PyErr_Format(PyExc_TypeError,
                        "SetFeatureSetDefaults called with invalid type");
  }
  const upb_MessageDef* m = PyUpb_Message_GetMsgdef(defaults);
  const char* file_proto_name =
      PYUPB_DESCRIPTOR_PROTO_PACKAGE ".FeatureSetDefaults";
  if (strcmp(upb_MessageDef_FullName(m), file_proto_name) != 0) {
    return PyErr_Format(
        PyExc_TypeError,
        "SetFeatureSetDefaults called with invalid type: got %s, expected %s",
        upb_MessageDef_FullName(m), file_proto_name);
  }
  PyObject* subargs = PyTuple_New(0);
  if (!subargs) return NULL;
  PyObject* py_serialized =
      PyUpb_Message_SerializeToString(defaults, subargs, NULL);
  Py_DECREF(subargs);
  if (!py_serialized) return NULL;
  char* serialized;
  Py_ssize_t size;
  if (PyBytes_AsStringAndSize(py_serialized, &serialized, &size) < 0) {
    goto err;
  }

  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  upb_Status status;
  if (!upb_DefPool_SetFeatureSetDefaults(self->symtab, serialized, size,
                                         &status)) {
    PyErr_SetString(PyExc_ValueError, upb_Status_ErrorMessage(&status));
    goto err;
  }

  Py_DECREF(py_serialized);
  Py_RETURN_NONE;
err:
  Py_DECREF(py_serialized);
  return NULL;
}

/*
 * PyUpb_DescriptorPool_FindFileByName()
 *
 * Implements:
 *   DescriptorPool.FindFileByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindFileByName(PyObject* _self,
                                                     PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  const upb_FileDef* file = upb_DefPool_FindFileByNameWithSize(
      self->symtab, name, PyObject_Size(arg));
  if (file == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadFilename(self, arg, 0, NULL)) return NULL;
    file = upb_DefPool_FindFileByNameWithSize(self->symtab, name,
                                              PyObject_Size(arg));
  }
  if (file == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find file %S", arg);
  }

  return PyUpb_FileDescriptor_Get(_self, file);
}

/*
 * PyUpb_DescriptorPool_FindExtensionByName()
 *
 * Implements:
 *   DescriptorPool.FindExtensionByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindExtensionByName(PyObject* _self,
                                                          PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  const upb_FieldDef* field = upb_DefPool_FindExtensionByNameWithSize(
      self->symtab, name, PyObject_Size(arg));
  if (field == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    field = upb_DefPool_FindExtensionByNameWithSize(self->symtab, name,
                                                    PyObject_Size(arg));
  }
  if (field == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find extension %S", arg);
  }

  return PyUpb_FieldDescriptor_Get(_self, field);
}

/*
 * PyUpb_DescriptorPool_FindMessageTypeByName()
 *
 * Implements:
 *   DescriptorPool.FindMessageTypeByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindMessageTypeByName(PyObject* _self,
                                                            PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;
  Py_ssize_t name_size = PyObject_Size(arg);

  const upb_MessageDef* m =
      upb_DefPool_FindMessageByNameWithSize(self->symtab, name, name_size);
  if (m == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    m = upb_DefPool_FindMessageByNameWithSize(self->symtab, name, name_size);
  }
  if (m == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find message %S", arg);
  }

  return PyUpb_Descriptor_Get(_self, m);
}

// Splits a dotted symbol like foo.bar.baz on the last dot.  Returns the portion
// after the last dot (baz) and updates `*parent_size` to the length of the
// parent (foo.bar).  Returns NULL if no dots were present.
static const char* PyUpb_DescriptorPool_SplitSymbolName(const char* sym,
                                                        size_t* parent_size) {
  const char* last_dot = strrchr(sym, '.');
  if (!last_dot) return NULL;
  *parent_size = last_dot - sym;
  return last_dot + 1;
}

/*
 * PyUpb_DescriptorPool_FindFieldByName()
 *
 * Implements:
 *   DescriptorPool.FindFieldByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindFieldByName(PyObject* _self,
                                                      PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  size_t parent_size;
  const char* child = PyUpb_DescriptorPool_SplitSymbolName(name, &parent_size);
  const upb_FieldDef* f = NULL;
  if (child) {
    const upb_MessageDef* parent =
        upb_DefPool_FindMessageByNameWithSize(self->symtab, name, parent_size);
    if (parent == NULL && self->db) {
      if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
      parent = upb_DefPool_FindMessageByNameWithSize(self->symtab, name,
                                                     parent_size);
    }
    if (parent) {
      f = upb_MessageDef_FindFieldByNameWithSize(
          parent, child, PyObject_Size(arg) - parent_size - 1);
    }
  }

  if (!f) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find field %S", arg);
  }

  return PyUpb_FieldDescriptor_Get(_self, f);
}

/*
 * PyUpb_DescriptorPool_FindEnumTypeByName()
 *
 * Implements:
 *   DescriptorPool.FindEnumTypeByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindEnumTypeByName(PyObject* _self,
                                                         PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  const upb_EnumDef* e = upb_DefPool_FindEnumByNameWithSize(self->symtab, name,
                                                            PyObject_Size(arg));
  if (e == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    e = upb_DefPool_FindEnumByNameWithSize(self->symtab, name,
                                           PyObject_Size(arg));
  }
  if (e == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find enum %S", arg);
  }

  return PyUpb_EnumDescriptor_Get(_self, e);
}

/*
 * PyUpb_DescriptorPool_FindOneofByName()
 *
 * Implements:
 *   DescriptorPool.FindOneofByName(self, name)
 */
static PyObject* PyUpb_DescriptorPool_FindOneofByName(PyObject* _self,
                                                      PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  size_t parent_size;
  const char* child = PyUpb_DescriptorPool_SplitSymbolName(name, &parent_size);

  if (child) {
    const upb_MessageDef* parent =
        upb_DefPool_FindMessageByNameWithSize(self->symtab, name, parent_size);
    if (parent == NULL && self->db) {
      if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
      parent = upb_DefPool_FindMessageByNameWithSize(self->symtab, name,
                                                     parent_size);
    }
    if (parent) {
      const upb_OneofDef* o = upb_MessageDef_FindOneofByNameWithSize(
          parent, child, PyObject_Size(arg) - parent_size - 1);
      if (!o) {
        return PyErr_Format(PyExc_KeyError, "Couldn't find oneof %S", arg);
      }
      return PyUpb_OneofDescriptor_Get(_self, o);
    }
  }

  return PyErr_Format(PyExc_KeyError, "Couldn't find oneof %S", arg);
}

static PyObject* PyUpb_DescriptorPool_FindServiceByName(PyObject* _self,
                                                        PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;

  const upb_ServiceDef* s = upb_DefPool_FindServiceByNameWithSize(
      self->symtab, name, PyObject_Size(arg));
  if (s == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    s = upb_DefPool_FindServiceByNameWithSize(self->symtab, name,
                                              PyObject_Size(arg));
  }
  if (s == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find service %S", arg);
  }

  return PyUpb_ServiceDescriptor_Get(_self, s);
}

static PyObject* PyUpb_DescriptorPool_FindMethodByName(PyObject* _self,
                                                       PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;
  size_t parent_size;
  const char* child = PyUpb_DescriptorPool_SplitSymbolName(name, &parent_size);

  if (!child) goto err;
  const upb_ServiceDef* parent =
      upb_DefPool_FindServiceByNameWithSize(self->symtab, name, parent_size);
  if (parent == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    parent =
        upb_DefPool_FindServiceByNameWithSize(self->symtab, name, parent_size);
  }
  if (!parent) goto err;
  const upb_MethodDef* m = upb_ServiceDef_FindMethodByNameWithSize(
      parent, child, PyObject_Size(arg) - parent_size - 1);
  if (!m) goto err;
  return PyUpb_MethodDescriptor_Get(_self, m);

err:
  return PyErr_Format(PyExc_KeyError, "Couldn't find method %S", arg);
}

static PyObject* PyUpb_DescriptorPool_FindFileContainingSymbol(PyObject* _self,
                                                               PyObject* arg) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;

  const char* name = PyUpb_VerifyStrData(arg);
  if (!name) return NULL;
  if (PyObject_Size(arg) != strlen(name)) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find symbol %S", arg);
  }

  const upb_FileDef* f =
      upb_DefPool_FindFileContainingSymbol(self->symtab, name);
  if (f == NULL && self->db) {
    if (!PyUpb_DescriptorPool_TryLoadSymbol(self, arg)) return NULL;
    f = upb_DefPool_FindFileContainingSymbol(self->symtab, name);
  }
  if (f == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find symbol %S", arg);
  }

  return PyUpb_FileDescriptor_Get(_self, f);
}

static PyObject* PyUpb_DescriptorPool_FindExtensionByNumber(PyObject* _self,
                                                            PyObject* args) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  PyObject* message_descriptor;
  int number;
  if (!PyArg_ParseTuple(args, "Oi", &message_descriptor, &number)) {
    return NULL;
  }

  const upb_MessageDef* message_def =
      PyUpb_Descriptor_GetDef(message_descriptor);
  if (!message_def) return NULL;
  const upb_FieldDef* f =
      upb_DefPool_FindExtensionByNumber(self->symtab, message_def, number);
  if (f == NULL && self->db) {
    if (PyUpb_DescriptorPool_TryLoadExtension(self, message_def, number)) {
      f = upb_DefPool_FindExtensionByNumber(self->symtab, message_def, number);
    } else if (PyErr_Occurred()) {
      return NULL;
    }
  }
  if (f == NULL) {
    return PyErr_Format(PyExc_KeyError, "Couldn't find Extension %d", number);
  }

  return PyUpb_FieldDescriptor_Get(_self, f);
}

static PyObject* PyUpb_DescriptorPool_FindAllExtensions(PyObject* _self,
                                                        PyObject* msg_desc) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  const upb_MessageDef* m = PyUpb_Descriptor_GetDef(msg_desc);
  if (!m) return NULL;
  if (self->db) {
    if (!PyUpb_DescriptorPool_TryLoadAllExtensions(self, m)) return NULL;
  }
  size_t n;
  const upb_FieldDef** ext = upb_DefPool_GetAllExtensions(self->symtab, m, &n);
  PyObject* ret = PyList_New(n);
  if (!ret) goto done;
  for (size_t i = 0; i < n; i++) {
    PyObject* field = PyUpb_FieldDescriptor_Get(_self, ext[i]);
    if (!field) {
      Py_DECREF(ret);
      ret = NULL;
      goto done;
    }
    PyList_SetItem(ret, i, field);
  }
done:
  free(ext);
  return ret;
}

static PyMethodDef PyUpb_DescriptorPool_Methods[] = {
    {"Add", PyUpb_DescriptorPool_Add, METH_O,
     "Adds the FileDescriptorProto and its types to this pool."},
    {"AddSerializedFile", PyUpb_DescriptorPool_AddSerializedFile, METH_O,
     "Adds a serialized FileDescriptorProto to this pool."},
    {"SetFeatureSetDefaults", PyUpb_DescriptorPool_SetFeatureSetDefaults,
     METH_O, "Sets the default feature mappings used during the build."},
    {"FindFileByName", PyUpb_DescriptorPool_FindFileByName, METH_O,
     "Searches for a file descriptor by its .proto name."},
    {"FindMessageTypeByName", PyUpb_DescriptorPool_FindMessageTypeByName,
     METH_O, "Searches for a message descriptor by full name."},
    {"FindFieldByName", PyUpb_DescriptorPool_FindFieldByName, METH_O,
     "Searches for a field descriptor by full name."},
    {"FindExtensionByName", PyUpb_DescriptorPool_FindExtensionByName, METH_O,
     "Searches for extension descriptor by full name."},
    {"FindEnumTypeByName", PyUpb_DescriptorPool_FindEnumTypeByName, METH_O,
     "Searches for enum type descriptor by full name."},
    {"FindOneofByName", PyUpb_DescriptorPool_FindOneofByName, METH_O,
     "Searches for oneof descriptor by full name."},
    {"FindServiceByName", PyUpb_DescriptorPool_FindServiceByName, METH_O,
     "Searches for service descriptor by full name."},
    {"FindMethodByName", PyUpb_DescriptorPool_FindMethodByName, METH_O,
     "Searches for method descriptor by full name."},
    {"FindFileContainingSymbol", PyUpb_DescriptorPool_FindFileContainingSymbol,
     METH_O, "Gets the FileDescriptor containing the specified symbol."},
    {"FindExtensionByNumber", PyUpb_DescriptorPool_FindExtensionByNumber,
     METH_VARARGS, "Gets the extension descriptor for the given number."},
    {"FindAllExtensions", PyUpb_DescriptorPool_FindAllExtensions, METH_O,
     "Gets all known extensions of the given message descriptor."},
    {NULL}};

static PyObject* PyUpb_DescriptorPool_GetObjCacheCount(PyObject* _self,
                                                       void* closure) {
  PyUpb_DescriptorPool* self = (PyUpb_DescriptorPool*)_self;
  return PyLong_FromSize_t(PyUpb_WeakMap_Count(self->obj_cache));
}

static PyGetSetDef PyUpb_DescriptorPool_Getters[] = {
    {"_obj_cache_count", PyUpb_DescriptorPool_GetObjCacheCount, NULL,
     "Number of entries in obj_cache.", NULL},
    {NULL}};

static PyType_Slot PyUpb_DescriptorPool_Slots[] = {
    {Py_tp_clear, PyUpb_DescriptorPool_Clear},
    {Py_tp_dealloc, PyUpb_DescriptorPool_Dealloc},
    {Py_tp_getset, PyUpb_DescriptorPool_Getters},
    {Py_tp_methods, PyUpb_DescriptorPool_Methods},
    {Py_tp_new, PyUpb_DescriptorPool_New},
    {Py_tp_traverse, PyUpb_DescriptorPool_Traverse},
    {0, NULL}};

static PyType_Spec PyUpb_DescriptorPool_Spec = {
    PYUPB_MODULE_NAME ".DescriptorPool",
    sizeof(PyUpb_DescriptorPool),
    0,  // tp_itemsize
#if PYUPB_MIN_PY_VERSION_HEX >= 0x030C0000
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC | Py_TPFLAGS_MANAGED_WEAKREF,
#else
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_HAVE_GC,
#endif
    PyUpb_DescriptorPool_Slots,
};

// -----------------------------------------------------------------------------
// Top Level
// -----------------------------------------------------------------------------

bool PyUpb_InitDescriptorPool(PyObject* m) {
  PyUpb_ModuleState* state = PyUpb_ModuleState_GetFromModule(m);
  state->obj_cache = PyUpb_WeakMap_New();
  if (!state->obj_cache) return false;

  // Associate DescriptorPool with `m` so DescriptorPool.__new__() can recover
  // the module via PyType_GetModule(type) without calling PyState_FindModule().
  // Because PyUpb_DescriptorPool_Spec does not set Py_TPFLAGS_BASETYPE, `type`
  // is always DescriptorPool itself (never a Python subclass).
  PyObject* type =
      PyType_FromModuleAndSpec(m, &PyUpb_DescriptorPool_Spec, NULL);
  if (!type) return false;
  if (PyModule_AddObject(m, "DescriptorPool", type) < 0) {
    Py_DECREF(type);
    return false;
  }
  state->descriptor_pool_type = (PyTypeObject*)type;

  state->default_pool = PyUpb_DescriptorPool_DoCreateWithCache(
      m, state->descriptor_pool_type, NULL, state->obj_cache);
  return state->default_pool &&
         PyModule_AddObject(m, "default_pool", state->default_pool) == 0;
}
