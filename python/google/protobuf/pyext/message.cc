// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

// Author: anuraag@google.com (Anuraag Agrawal)
// Author: tibell@google.com (Johan Tibell)

#include "google/protobuf/pyext/message.h"

#include <Python.h>
#include <structmember.h>  // A Python header file.

#include <algorithm>
#include <atomic>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "absl/base/optimization.h"
#include "absl/cleanup/cleanup.h"
#include "absl/log/absl_check.h"
#include "absl/strings/match.h"
#include "absl/strings/str_cat.h"

#ifndef PyVarObject_HEAD_INIT
#define PyVarObject_HEAD_INIT(type, size) PyObject_HEAD_INIT(type) size,
#endif
#ifndef Py_TYPE
#define Py_TYPE(ob) (((PyObject*)(ob))->ob_type)
#endif
#include "google/protobuf/descriptor.pb.h"
#include "absl/strings/escaping.h"
#include "absl/strings/string_view.h"
#include "google/protobuf/descriptor.h"
#include "google/protobuf/io/coded_stream.h"
#include "google/protobuf/io/strtod.h"
#include "google/protobuf/io/zero_copy_stream_impl_lite.h"
#include "google/protobuf/map_field.h"
#include "google/protobuf/message.h"
#include "google/protobuf/parse_context.h"
#include "google/protobuf/text_format.h"
#include "google/protobuf/unknown_field_set.h"
#include "google/protobuf/util/message_differencer.h"
#include "google/protobuf/breaking_changes.h"
#include "google/protobuf/pyext/container_base.h"
#include "google/protobuf/pyext/descriptor.h"
#include "google/protobuf/pyext/descriptor_pool.h"
#include "google/protobuf/pyext/extension_dict.h"
#include "google/protobuf/pyext/field.h"
#include "google/protobuf/pyext/free_threading/access_guard.h"
#include "google/protobuf/pyext/map_container.h"
#include "google/protobuf/pyext/message_factory.h"
#include "google/protobuf/pyext/message_tree.h"
#include "google/protobuf/pyext/repeated_composite_container.h"
#include "google/protobuf/pyext/repeated_scalar_container.h"
#include "google/protobuf/pyext/safe_numerics.h"
#include "google/protobuf/pyext/scoped_pyobject_ptr.h"
#include "google/protobuf/pyext/unknown_field_set.h"

// clang-format off
#include "google/protobuf/port_def.inc"
// clang-format on

#define PyString_AsStringAndSize(ob, charpp, sizep)              \
  (PyUnicode_Check(ob)                                           \
       ? ((*(charpp) = const_cast<char*>(                        \
               PyUnicode_AsUTF8AndSize(ob, (sizep)))) == nullptr \
              ? -1                                               \
              : 0)                                               \
       : PyBytes_AsStringAndSize(ob, (charpp), (sizep)))

#define PROTOBUF_PYTHON_PUBLIC "google.protobuf"
#define PROTOBUF_PYTHON_INTERNAL "google.protobuf.internal"

namespace google {
namespace protobuf {
namespace python {

class MessageReflectionFriend {
 public:
  static void UnsafeShallowSwapFields(
      Message* lhs, Message* rhs,
      const std::vector<const FieldDescriptor*>& fields) {
    lhs->GetReflection()->UnsafeShallowSwapFields(lhs, rhs, fields);
  }

  static void SetString(absl::string_view value, Message* message,
                        const FieldDescriptor* descriptor,
                        const Reflection* reflection, bool append, int index) {
    if (append) {
      reflection->AddStringView(message, descriptor, value);
    } else if (index < 0) {
      reflection->SetStringView(message, descriptor, value);
    } else {
      reflection->SetRepeatedStringView(message, descriptor, index, value);
    }
  }
};

static PyObject* kDESCRIPTOR;
static PyObject* kMessageFactory;
PyObject* EnumTypeWrapper_class;
static PyObject* PythonMessage_class;
static PyObject* kEmptyWeakref;
static PyObject* WKT_classes = nullptr;

namespace message_meta {

namespace {
// Copied over from internal 'google/protobuf/stubs/strutil.h'.
inline void LowerString(std::string* s) {
  std::string::iterator end = s->end();
  for (std::string::iterator i = s->begin(); i != end; ++i) {
    // tolower() changes based on locale.  We don't want this!
    if ('A' <= *i && *i <= 'Z') *i += 'a' - 'A';
  }
}
}  // namespace

// Finalize the creation of the Message class.
static int AddDescriptors(PyObject* cls, const Descriptor* descriptor) {
  // For each field set: cls.<field>_FIELD_NUMBER = <number>
  for (int i = 0; i < descriptor->field_count(); ++i) {
    const FieldDescriptor* field_descriptor = descriptor->field(i);
    ScopedPyObjectPtr property(NewFieldProperty(field_descriptor));
    if (property == nullptr) {
      return -1;
    }
    if (PyObject_SetAttrString(cls,
                               std::string(field_descriptor->name()).c_str(),
                               property.get()) < 0) {
      return -1;
    }
  }

  // For each enum set cls.<enum name> = EnumTypeWrapper(<enum descriptor>).
  for (int i = 0; i < descriptor->enum_type_count(); ++i) {
    const EnumDescriptor* enum_descriptor = descriptor->enum_type(i);
    ScopedPyObjectPtr enum_type(
        PyEnumDescriptor_FromDescriptor(enum_descriptor));
    if (enum_type == nullptr) {
      return -1;
    }
    // Add wrapped enum type to message class.
    ScopedPyObjectPtr wrapped(PyObject_CallFunctionObjArgs(
        EnumTypeWrapper_class, enum_type.get(), nullptr));
    if (wrapped == nullptr) {
      return -1;
    }
    if (PyObject_SetAttrString(cls,
                               std::string(enum_descriptor->name()).c_str(),
                               wrapped.get()) == -1) {
      return -1;
    }

    // For each enum value add cls.<name> = <number>
    for (int j = 0; j < enum_descriptor->value_count(); ++j) {
      const EnumValueDescriptor* enum_value_descriptor =
          enum_descriptor->value(j);
      ScopedPyObjectPtr value_number(
          PyLong_FromLong(enum_value_descriptor->number()));
      if (value_number == nullptr) {
        return -1;
      }
      if (PyObject_SetAttrString(
              cls, std::string(enum_value_descriptor->name()).c_str(),
              value_number.get()) == -1) {
        return -1;
      }
    }
  }

  // For each extension set cls.<extension name> = <extension descriptor>.
  //
  // Extension descriptors come from
  // <message descriptor>.extensions_by_name[name]
  // which was defined previously.
  for (int i = 0; i < descriptor->extension_count(); ++i) {
    const google::protobuf::FieldDescriptor* field = descriptor->extension(i);
    ScopedPyObjectPtr extension_field(PyFieldDescriptor_FromDescriptor(field));
    if (extension_field == nullptr) {
      return -1;
    }

    // Add the extension field to the message class.
    if (PyObject_SetAttrString(cls, std::string(field->name()).c_str(),
                               extension_field.get()) == -1) {
      return -1;
    }
  }

  return 0;
}

static PyObject* New(PyTypeObject* type, PyObject* args, PyObject* kwargs) {
  static const char* kwlist[] = {"name", "bases", "dict", nullptr};
  PyObject *name, *bases, *dict;

  // Check arguments: (name, bases, dict)
  if (!PyArg_ParseTupleAndKeywords(
          args, kwargs, "UO!O!:type", const_cast<char**>(kwlist), &name,
          &PyTuple_Type, &bases, &PyDict_Type, &dict)) {
    return nullptr;
  }

  // Check bases: only (), or (message.Message,) are allowed
  if (!(PyTuple_GET_SIZE(bases) == 0 ||
        (PyTuple_GET_SIZE(bases) == 1 &&
         PyTuple_GET_ITEM(bases, 0) == PythonMessage_class))) {
    PyErr_SetString(PyExc_TypeError,
                    "A Message class can only inherit from Message");
    return nullptr;
  }

  // Check dict['DESCRIPTOR']
  PyObject* py_descriptor = PyDict_GetItem(dict, kDESCRIPTOR);
  if (py_descriptor == nullptr) {
    PyErr_SetString(PyExc_TypeError, "Message class has no DESCRIPTOR");
    return nullptr;
  }
  if (!PyObject_TypeCheck(py_descriptor, &PyMessageDescriptor_Type)) {
    PyErr_Format(PyExc_TypeError, "Expected a message Descriptor, got %s",
                 py_descriptor->ob_type->tp_name);
    return nullptr;
  }
  const Descriptor* message_descriptor =
      PyMessageDescriptor_AsDescriptor(py_descriptor);
  if (message_descriptor == nullptr) {
    return nullptr;
  }

  // Messages have no __dict__
  ScopedPyObjectPtr slots(PyTuple_New(0));
  if (PyDict_SetItemString(dict, "__slots__", slots.get()) < 0) {
    return nullptr;
  }

  // Build the arguments to the base metaclass.
  // We change the __bases__ classes.
  ScopedPyObjectPtr new_args;

  if (WKT_classes == nullptr) {
    ScopedPyObjectPtr well_known_types(
        PyImport_ImportModule(PROTOBUF_PYTHON_INTERNAL ".well_known_types"));
    ABSL_DCHECK(well_known_types != nullptr);

    WKT_classes = PyObject_GetAttrString(well_known_types.get(), "WKTBASES");
    ABSL_DCHECK(WKT_classes != nullptr);
  }

  PyObject* well_known_class = PyDict_GetItemString(
      WKT_classes, std::string(message_descriptor->full_name()).c_str());
  if (well_known_class == nullptr) {
    new_args.reset(Py_BuildValue("O(OO)O", name, CMessage_Type,
                                 PythonMessage_class, dict));
  } else {
    new_args.reset(Py_BuildValue("O(OOO)O", name, CMessage_Type,
                                 PythonMessage_class, well_known_class, dict));
  }

  if (new_args == nullptr) {
    return nullptr;
  }
  // Call the base metaclass.
  ScopedPyObjectPtr result(PyType_Type.tp_new(type, new_args.get(), nullptr));
  if (result == nullptr) {
    return nullptr;
  }
  CMessageClass* newtype = reinterpret_cast<CMessageClass*>(result.get());

  // Cache the descriptor, both as Python object and as C++ pointer.
  const Descriptor* descriptor =
      PyMessageDescriptor_AsDescriptor(py_descriptor);
  if (descriptor == nullptr) {
    return nullptr;
  }
  Py_INCREF(py_descriptor);
  newtype->py_message_descriptor = py_descriptor;
  newtype->message_descriptor = descriptor;
  // TODO: Don't always use the canonical pool of the descriptor,
  // use the MessageFactory optionally passed in the class dict.
  PyDescriptorPool* py_descriptor_pool =
      GetDescriptorPool_FromPool(descriptor->file()->pool());
  if (py_descriptor_pool == nullptr) {
    return nullptr;
  }

  PyObject* py_message_factory_obj = PyDict_GetItem(dict, kMessageFactory);
  PyMessageFactory* py_message_factory = nullptr;
  if (py_message_factory_obj == nullptr) {
    py_message_factory = py_descriptor_pool->py_message_factory;
  } else {
    py_message_factory =
        reinterpret_cast<PyMessageFactory*>(py_message_factory_obj);
  }

  newtype->py_message_factory = py_message_factory;
  Py_INCREF(newtype->py_message_factory);

  // Register the message in the MessageFactory.
  // TODO: Move this call to MessageFactory.GetPrototype() when the
  // MessageFactory is fully implemented in C++.
  if (message_factory::RegisterMessageClass(newtype->py_message_factory,
                                            descriptor, newtype) < 0) {
    return nullptr;
  }

  // Continue with type initialization: add other descriptors, enum values...
  if (AddDescriptors(result.get(), descriptor) < 0) {
    return nullptr;
  }
  return result.release();
}

static void Dealloc(PyObject* pself) {
  CMessageClass* self = reinterpret_cast<CMessageClass*>(pself);
  Py_XDECREF(self->py_message_descriptor);
  Py_XDECREF(self->py_message_factory);
  return PyType_Type.tp_dealloc(pself);
}

static int GcTraverse(PyObject* pself, visitproc visit, void* arg) {
  CMessageClass* self = reinterpret_cast<CMessageClass*>(pself);
  Py_VISIT(self->py_message_descriptor);
  Py_VISIT(self->py_message_factory);
  return PyType_Type.tp_traverse(pself, visit, arg);
}

static int GcClear(PyObject* pself) {
  // It's important to keep the descriptor and factory alive, until the
  // C++ message is fully destructed.
  return PyType_Type.tp_clear(pself);
}

static PyGetSetDef Getters[] = {
    {nullptr},
};

// Compute some class attributes on the fly:
// - All the _FIELD_NUMBER attributes, for all fields and nested extensions.
// Returns a new reference, or NULL with an exception set.
static PyObject* GetClassAttribute(CMessageClass* self, PyObject* name) {
  char* attr;
  Py_ssize_t attr_size;
  static const char kSuffix[] = "_FIELD_NUMBER";
  if (PyString_AsStringAndSize(name, &attr, &attr_size) >= 0 &&
      absl::EndsWith(absl::string_view(attr, attr_size), kSuffix)) {
    std::string field_name(attr, attr_size - sizeof(kSuffix) + 1);
    LowerString(&field_name);

    // Try to find a field with the given name, without the suffix.
    const FieldDescriptor* field =
        self->message_descriptor->FindFieldByLowercaseName(field_name);
    if (!field) {
      // Search nested extensions as well.
      field =
          self->message_descriptor->FindExtensionByLowercaseName(field_name);
    }
    if (field) {
      return PyLong_FromLong(field->number());
    }
  }
  PyErr_SetObject(PyExc_AttributeError, name);
  return nullptr;
}

static PyObject* GetAttr(PyObject* pself, PyObject* name) {
  CMessageClass* self = reinterpret_cast<CMessageClass*>(pself);
  PyObject* result = CMessageClass_Type->tp_base->tp_getattro(pself, name);
  if (result != nullptr) {
    return result;
  }
  if (!PyErr_ExceptionMatches(PyExc_AttributeError)) {
    return nullptr;
  }

  PyErr_Clear();
  return GetClassAttribute(self, name);
}

}  // namespace message_meta

// Protobuf has a 64MB limit built in, this variable will override this. Please
// do not enable this unless you fully understand the implications: protobufs
// must all be kept in memory at the same time, so if they grow too big you may
// get OOM errors. The protobuf APIs do not provide any tools for processing
// protobufs in chunks.  If you have protos this big you should break them up if
// it is at all convenient to do so.
#ifdef PROTOBUF_PYTHON_ALLOW_OVERSIZE_PROTOS
static std::atomic<bool> allow_oversize_protos{true};
#else
static std::atomic<bool> allow_oversize_protos{false};
#endif

static PyTypeObject _CMessageClass_Type = {
    PyVarObject_HEAD_INIT(&PyType_Type, 0) FULL_MODULE_NAME
    ".MessageMeta",         // tp_name
    sizeof(CMessageClass),  // tp_basicsize
    0,                      // tp_itemsize
    message_meta::Dealloc,  // tp_dealloc
#if PY_VERSION_HEX < 0x03080000
    nullptr, /* tp_print */
#else
    0, /* tp_vectorcall_offset */
#endif
    nullptr,                // tp_getattr
    nullptr,                // tp_setattr
    nullptr,                // tp_compare
    nullptr,                // tp_repr
    nullptr,                // tp_as_number
    nullptr,                // tp_as_sequence
    nullptr,                // tp_as_mapping
    nullptr,                // tp_hash
    nullptr,                // tp_call
    nullptr,                // tp_str
    message_meta::GetAttr,  // tp_getattro
    nullptr,                // tp_setattro
    nullptr,                // tp_as_buffer
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE | Py_TPFLAGS_HAVE_GC,  // tp_flags
    "The metaclass of ProtocolMessages",                            // tp_doc
    message_meta::GcTraverse,  // tp_traverse
    message_meta::GcClear,     // tp_clear
    nullptr,                   // tp_richcompare
    0,                         // tp_weaklistoffset
    nullptr,                   // tp_iter
    nullptr,                   // tp_iternext
    nullptr,                   // tp_methods
    nullptr,                   // tp_members
    message_meta::Getters,     // tp_getset
    nullptr,                   // tp_base
    nullptr,                   // tp_dict
    nullptr,                   // tp_descr_get
    nullptr,                   // tp_descr_set
    0,                         // tp_dictoffset
    nullptr,                   // tp_init
    nullptr,                   // tp_alloc
    message_meta::New,         // tp_new
};
PyTypeObject* CMessageClass_Type = &_CMessageClass_Type;

static CMessageClass* CheckMessageClass(PyTypeObject* cls) {
  if (!PyObject_TypeCheck(cls, CMessageClass_Type)) {
    PyErr_Format(PyExc_TypeError, "Class %s is not a Message", cls->tp_name);
    return nullptr;
  }
  return reinterpret_cast<CMessageClass*>(cls);
}

static const Descriptor* GetMessageDescriptor(PyTypeObject* cls) {
  CMessageClass* type = CheckMessageClass(cls);
  if (type == nullptr) {
    return nullptr;
  }
  return type->message_descriptor;
}

// Forward declarations
namespace cmessage {
// The implementation of the functions that need access to CMessage's private
// members. CMessage befriends this struct instead of each function.
struct Impl {
  static Message* AssureWritable(CMessage* self, const WriteAccess& lock,
                                 const WriteReadSource* src);
  static CMessage* NewCMessage(CMessageClass* type);
  static void Dealloc(CMessage* self);
  template <typename Vec>
  static int InternalReparentFields(CMessage* self,
                                    const Vec& messages_to_release,
                                    const Vec& containers_to_release,
                                    const WriteAccess& lock,
                                    const WriteReadSource* src);
  static PyObject* NewMessageOwnedExternally(Message* message,
                                             PyObject* py_message_factory);
  static Message* GetMutableMessagePointer(PyObject* msg);
  struct PendingMergeReleases {
    struct OneofField {
      ScopedPythonPtr<CMessage> owner;
      const FieldDescriptor* field;
    };
    struct MapValue {
      ScopedPythonPtr<CMessage> owner;
      Message* sub;
    };
    std::vector<OneofField> oneof_fields;
    std::vector<MapValue> map_values;
  };
  static int CollectReleasesBeforeMerge(CMessage* self, const Message& other,
                                        const WriteAccess& lock,
                                        const WriteReadSource* src,
                                        PendingMergeReleases* pending);
  // `src` is the WriteReadSource when called from inside WithWriteRead(), else
  // nullptr.
  static int MaybeReleaseBeforeMerge(CMessage* self, const Message& other,
                                     const WriteAccess& lock,
                                     const WriteReadSource* src);
  static PyObject* GetFieldValue(CMessage* self,
                                 const FieldDescriptor* field_descriptor);
  static PyObject* GetCompositeField(const CMessage* self,
                                     const FieldDescriptor* field_descriptor);
  static void SetCompositeField(CMessage* self, const FieldDescriptor* field,
                                PyObject*& value, const ReadAccess& access);
  static void SetSubmessage(CMessage* self, CMessage*& submessage,
                            const ReadAccess& access);
  static int InternalReleaseFieldByDescriptor(
      CMessage* self, const FieldDescriptor* field_descriptor,
      const WriteAccess& lock, const WriteReadSource* src);
  static int InternalClear(CMessage* self, const WriteAccess& w,
                           const WriteReadSource* src);
  static void DCheckChildWrapper(const CMessage* parent, const void* key,
                                 PyObject* value, bool is_submessage_map,
                                 const WriteAccess& child_lock);
};

}  // namespace cmessage

// ---------------------------------------------------------------------

PyObject* EncodeError_class;
PyObject* DecodeError_class;
PyObject* FrozenInstanceError_class;
PyObject* PickleError_class;

PyObject* SetFrozenError(const char* msg) {
  PyErr_SetString(FrozenInstanceError_class, msg);
  return nullptr;
}

PyObject* SetMessageFrozenError() {
  return SetFrozenError("Message is immutable.");
}

int CheckFrozen(const CMessage* parent, const ReadAccess& access,
                const char* error_msg) {
  if (parent->IsFrozen(access)) {
    SetFrozenError(error_msg);
    return -1;
  }
  return 0;
}

static bool HasAncestor(const CMessage* self, const CMessage* ancestor,
                        const ReadAccess& access) {
  if (self->GetTree() != ancestor->GetTree()) {
    return false;
  }
  // Externally owned root messages store Py_None as their parent sentinel.
  for (const CMessage* curr = self->parent.Get(access);
       curr != nullptr && reinterpret_cast<const PyObject*>(curr) != Py_None;
       curr = curr->parent.Get(access)) {
    if (curr == ancestor) return true;
  }
  return false;
}
// Format an error message for unexpected types.
// Always return with an exception set.
void FormatTypeError(PyObject* arg, const char* expected_types) {
  // PyErr_Format() clears the current exception before evaluating %R.
  PyErr_Format(PyExc_TypeError,
               "%.100R has type %.100s, but expected one of: %s", arg,
               Py_TYPE(arg)->tp_name, expected_types);
}

void OutOfRangeError(PyObject* arg) {
  PyErr_Format(PyExc_ValueError, "Value out of range: %S", arg);
}

template <class RangeType, class ValueType>
bool VerifyIntegerCastAndRange(PyObject* arg, ValueType value) {
  if (ABSL_PREDICT_FALSE(value == -1 && PyErr_Occurred())) {
    if (PyErr_ExceptionMatches(PyExc_OverflowError)) {
      // Replace it with the same ValueError as pure python protos instead of
      // the default one.
      PyErr_Clear();
      OutOfRangeError(arg);
    }  // Otherwise propagate existing error.
    return false;
  }
  if (ABSL_PREDICT_FALSE(!IsValidNumericCast<RangeType>(value))) {
    OutOfRangeError(arg);
    return false;
  }
  return true;
}

template <class T>
bool CheckAndGetInteger(PyObject* arg, T* value) {
  // This effectively defines an integer as "an object that can be cast as
  // an integer and can be used as an ordinal number".
  // This definition includes everything with a valid __index__() implementation
  // and shouldn't cast the net too wide.
  if (!strcmp(Py_TYPE(arg)->tp_name, "numpy.ndarray") ||
      (!strcmp(Py_TYPE(arg)->tp_name, "bool")) ||
      ABSL_PREDICT_FALSE(!PyIndex_Check(arg))) {
    FormatTypeError(arg, "int");
    return false;
  }

  PyObject* arg_py_int = PyNumber_Index(arg);
  if (PyErr_Occurred()) {
    // Propagate existing error.
    return false;
  }

  if (std::numeric_limits<T>::min() == 0) {
    // Unsigned case.
    unsigned PY_LONG_LONG ulong_result = PyLong_AsUnsignedLongLong(arg_py_int);
    Py_DECREF(arg_py_int);
    if (VerifyIntegerCastAndRange<T, unsigned PY_LONG_LONG>(arg,
                                                            ulong_result)) {
      *value = static_cast<T>(ulong_result);
    } else {
      return false;
    }
  } else {
    // Signed case.
    Py_DECREF(arg_py_int);
    PY_LONG_LONG long_result = PyLong_AsLongLong(arg);
    if (VerifyIntegerCastAndRange<T, PY_LONG_LONG>(arg, long_result)) {
      *value = static_cast<T>(long_result);
    } else {
      return false;
    }
  }
  return true;
}

// These are referenced by repeated_scalar_container, and must
// be explicitly instantiated.
template bool CheckAndGetInteger<int32_t>(PyObject*, int32_t*);
template bool CheckAndGetInteger<int64_t>(PyObject*, int64_t*);
template bool CheckAndGetInteger<uint32_t>(PyObject*, uint32_t*);
template bool CheckAndGetInteger<uint64_t>(PyObject*, uint64_t*);

bool CheckAndGetDouble(PyObject* arg, double* value) {
  *value = PyFloat_AsDouble(arg);
  if (!strcmp(Py_TYPE(arg)->tp_name, "numpy.ndarray") ||
      ABSL_PREDICT_FALSE(*value == -1 && PyErr_Occurred())) {
    FormatTypeError(arg, "int, float");
    return false;
  }
  return true;
}

bool CheckAndGetFloat(PyObject* arg, float* value) {
  double double_value;
  if (!CheckAndGetDouble(arg, &double_value)) {
    return false;
  }
  *value = io::SafeDoubleToFloat(double_value);
  return true;
}

bool CheckAndGetBool(PyObject* arg, bool* value) {
  long long_value = PyLong_AsLong(arg);  // NOLINT
  if (long_value == -1 && PyErr_Occurred()) {
    // In NumPy 2.3, numpy.bool does not have an __index__ method and cannot
    // be converted to a long using PyLong_AsLong.
    if (!strcmp(Py_TYPE(arg)->tp_name, "numpy.bool")) {
      PyErr_Clear();
      int is_true = PyObject_IsTrue(arg);
      if (is_true >= 0) {
        *value = static_cast<bool>(is_true);
        return true;
      }
    }
    FormatTypeError(arg, "int, bool");
    return false;
  } else if (!strcmp(Py_TYPE(arg)->tp_name, "numpy.ndarray")) {
    FormatTypeError(arg, "int, bool");
    return false;
  }
  *value = static_cast<bool>(long_value);

  return true;
}

bool AllowInvalidUTF8(const FieldDescriptor* field) { return false; }

static bool BufferBytes(PyObject* obj, Py_buffer* view) {
  if (PyObject_GetBuffer(obj, view, PyBUF_SIMPLE) != 0) {
    PyErr_Clear();
    PyErr_SetString(
        PyExc_ValueError,
        "expected bytes, memoryview is not contiguous or has >1 dimensions");
    return false;
  }

  if (view->itemsize != 1) {
    PyErr_Format(PyExc_ValueError,
                 "expected bytes, memoryview of itemsize %zd found",
                 view->itemsize);
    PyBuffer_Release(view);
    return false;
  }
  return true;
}

std::optional<absl::string_view> CheckString(
    PyObject* arg, const FieldDescriptor* descriptor) {
  ABSL_DCHECK(descriptor->type() == FieldDescriptor::TYPE_STRING ||
              descriptor->type() == FieldDescriptor::TYPE_BYTES);
  if (descriptor->type() == FieldDescriptor::TYPE_STRING) {
    if (PyUnicode_Check(arg)) {
      // Use the str object's cached UTF-8 representation — no allocation.
      // The pointer is valid as long as arg is alive.
      Py_ssize_t utf8_len;
      const char* utf8 = PyUnicode_AsUTF8AndSize(arg, &utf8_len);
      if (utf8 == nullptr) return std::nullopt;
      return absl::string_view(utf8, utf8_len);
    }
  }

  if (PyBytes_Check(arg)) {
    absl::string_view value(PyBytes_AS_STRING(arg), PyBytes_GET_SIZE(arg));
    if (descriptor->type() == FieldDescriptor::TYPE_STRING &&
        !AllowInvalidUTF8(descriptor)) {
      PyObject* unicode =
          PyUnicode_FromStringAndSize(value.data(), value.size());
      if (unicode == nullptr) {
        return std::nullopt;
      }
      Py_DECREF(unicode);
    }
    return value;
  }
  if (PyMemoryView_Check(arg)) {
    Py_buffer view;
    if (!BufferBytes(arg, &view)) {
      return std::nullopt;
    }
    // This is OK as MemoryView guarantees that the underlying data is valid
    // for the lifetime of the view.
    absl::string_view value(static_cast<const char*>(view.buf), view.len);
    PyBuffer_Release(&view);
    if (descriptor->type() == FieldDescriptor::TYPE_STRING &&
        !AllowInvalidUTF8(descriptor)) {
      PyObject* unicode =
          PyUnicode_FromStringAndSize(value.data(), value.size());
      if (unicode == nullptr) {
        return std::nullopt;
      }
      Py_DECREF(unicode);
    }
    return value;
  }
  FormatTypeError(arg, "bytes, unicode, memoryview");
  return std::nullopt;
}

bool CheckAndSetString(PyObject* arg, Message* message,
                       const FieldDescriptor* field_descriptor,
                       const Reflection* reflection, bool append, int index) {
  if (std::optional<absl::string_view> value =
          CheckString(arg, field_descriptor);
      value.has_value()) {
    MessageReflectionFriend::SetString(*value, message, field_descriptor,
                                       reflection, append, index);
    return true;
  }
  return false;
}

PyObject* ToStringObject(const FieldDescriptor* descriptor,
                         const absl::string_view value) {
  if (descriptor->type() != FieldDescriptor::TYPE_STRING) {
    return PyBytes_FromStringAndSize(value.data(), value.length());
  }

  PyObject* result =
      PyUnicode_DecodeUTF8(value.data(), value.length(), nullptr);
  // If the string can't be decoded in UTF-8, just return a string object that
  // contains the raw bytes. This can't happen if the value was assigned using
  // the members of the Python message object, but can happen if the values were
  // parsed from the wire (binary).
  if (result == nullptr) {
    PyErr_Clear();
    result = PyBytes_FromStringAndSize(value.data(), value.length());
  }
  return result;
}

bool CheckFieldBelongsToMessage(const FieldDescriptor* field_descriptor,
                                const Message* message) {
  if (message->GetDescriptor() == field_descriptor->containing_type()) {
    return true;
  }
  PyErr_Format(PyExc_KeyError, "Field '%s' does not belong to message '%s'",
               std::string(field_descriptor->full_name()).c_str(),
               std::string(message->GetDescriptor()->full_name()).c_str());
  return false;
}

bool CheckFieldBelongsToMessage(const FieldDescriptor* field_descriptor,
                                const CMessage* message) {
  if (message->GetDescriptor() == field_descriptor->containing_type()) {
    return true;
  }
  PyErr_Format(PyExc_KeyError, "Field '%s' does not belong to message '%s'",
               std::string(field_descriptor->full_name()).c_str(),
               std::string(message->GetDescriptor()->full_name()).c_str());
  return false;
}

namespace cmessage {

PyMessageFactory* GetFactoryForMessage(CMessage* message) {
  ABSL_DCHECK(PyObject_TypeCheck(message, CMessage_Type));
  return reinterpret_cast<CMessageClass*>(Py_TYPE(message))->py_message_factory;
}

// DCHECKs invariant (1) of ChildWrapperMap for the entry (key -> value) of one
// of parent's maps, where `child_lock` is write access to the child's tree.
// (This is parent's tree, except while MoveToTree() is moving parent's
// subtree to a new tree.)
void Impl::DCheckChildWrapper(const CMessage* parent, const void* key,
                              PyObject* value, bool is_submessage_map,
                              const WriteAccess& child_lock) {
#ifndef NDEBUG
  ContainerBase* child = reinterpret_cast<ContainerBase*>(value);
  ABSL_DCHECK_EQ(child->parent.Get(child_lock), parent);
  ABSL_DCHECK_EQ(&child->GetTree()->guard(), child_lock.guard());
  if (is_submessage_map) {
    ABSL_DCHECK(PyObject_TypeCheck(value, CMessage_Type));
    ABSL_DCHECK_EQ(reinterpret_cast<CMessage*>(value)->message.Get(child_lock),
                   key);
  } else {
    ABSL_DCHECK_EQ(child->parent_field_descriptor, key);
  }
#endif
}

}  // namespace cmessage

// Moves this message's child wrappers from old_lock's tree to new_tree, one
// node at a time (`this` itself has already been moved to new_tree, so its
// maps are accessed with new_lock, while its children are still on the old
// tree).
//
// While this runs, the subtree transiently contains nodes on both trees. That
// state is never observable: the caller holds write access to BOTH trees'
// guards, so no other thread can lock either one. A thread that loaded the old
// tree pointer before the move either fails to acquire the old guard, or
// acquires it after we release it and then fails the GetTree() re-check in
// WithTreeAccess(). The old tree stays alive via new_tree's prev_tree
// reference.
void CMessage::UpdateSubtreeChildrenTree(MessageTree* new_tree,
                                         const WriteAccess& old_lock,
                                         const WriteAccess& new_lock) {
  composite_fields.ForEach(
      [&](const void* key, PyObject* value) {
        cmessage::Impl::DCheckChildWrapper(this, key, value,
                                           /*is_submessage_map=*/false,
                                           old_lock);
        const FieldDescriptor* fd =
            reinterpret_cast<const FieldDescriptor*>(key);
        if (!fd->is_repeated() &&
            fd->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
          reinterpret_cast<CMessage*>(value)->MoveToTree(new_tree, old_lock,
                                                         new_lock);
        } else {
          reinterpret_cast<FieldContainer*>(value)->MoveToTree(
              new_tree, old_lock, new_lock);
        }
      },
      new_lock);

  child_submessages.ForEach(
      [&](const void* key, PyObject* value) {
        cmessage::Impl::DCheckChildWrapper(this, key, value,
                                           /*is_submessage_map=*/true,
                                           old_lock);
        reinterpret_cast<CMessage*>(value)->MoveToTree(new_tree, old_lock,
                                                       new_lock);
      },
      new_lock);
}

namespace cmessage {

static int MaybeReleaseOverlappingOneofField(CMessage* cmessage,
                                             const FieldDescriptor* field,
                                             const WriteAccess& lock,
                                             const WriteReadSource* src) {
  Message* message = Impl::AssureWritable(cmessage, lock, src);
  if (message == nullptr) return -1;
  const Reflection* reflection = message->GetReflection();
  if (!field->containing_oneof() ||
      !reflection->HasOneof(*message, field->containing_oneof()) ||
      reflection->HasField(*message, field)) {
    // No other field in this oneof, no need to release.
    return 0;
  }

  const OneofDescriptor* oneof = field->containing_oneof();
  const FieldDescriptor* existing_field =
      reflection->GetOneofFieldDescriptor(*message, oneof);
  if (existing_field->cpp_type() != FieldDescriptor::CPPTYPE_MESSAGE) {
    // Non-message fields don't need to be released.
    return 0;
  }
  if (Impl::InternalReleaseFieldByDescriptor(cmessage, existing_field, lock,
                                             src) < 0) {
    return -1;
  }
  return 0;
}

int Impl::CollectReleasesBeforeMerge(CMessage* self, const Message& other,
                                     const WriteAccess& lock,
                                     const WriteReadSource* src,
                                     PendingMergeReleases* pending) {
  const bool has_submessages = self->HasSubmessages(lock);
  if (!self->composite_fields.WasEverUsed(lock) && !has_submessages) {
    return 0;
  }

  Message* message = AssureWritable(self, lock, src);
  if (message == nullptr) return -1;
  const Reflection* reflection = message->GetReflection();
  const Reflection* other_reflection = other.GetReflection();
  PyMessageFactory* factory = GetFactoryForMessage(self);
  std::vector<std::pair<const FieldDescriptor*, ScopedPyObjectPtr>>
      nested_message_fields;
  self->composite_fields.ForEach(
      [&](const void* key, PyObject* value) {
        Impl::DCheckChildWrapper(self, key, value, /*is_submessage_map=*/false,
                                 lock);
        const FieldDescriptor* descriptor =
            reinterpret_cast<const FieldDescriptor*>(key);
        if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE &&
            // For normal repeated message, MergeFrom will append the messages.
            // Message maps are handled via child_submessages below.
            !descriptor->is_repeated() &&
            reflection->HasField(*message, descriptor)) {
          if (other_reflection->HasField(other, descriptor)) {
            Py_INCREF(value);
            nested_message_fields.emplace_back(descriptor, value);
          } else {
            // Release oneof message if the other message has set a different
            // oneof
            const OneofDescriptor* oneof = descriptor->containing_oneof();
            if (oneof && other_reflection->HasOneof(other, oneof)) {
              Py_INCREF(self);
              pending->oneof_fields.push_back(
                  {ScopedPythonPtr<CMessage>(self), descriptor});
            }
          }
        }
      },
      lock);

  // Collect overwritten message-map values while `other` is still intact.
  // Detachment runs only after the entire tree walk finishes so that
  // swapping out a detached map value cannot empty `other` when `other` is a
  // descendant of `self` (possible when !PROTOBUF_PY_FUTURE_SELF_MERGE_RAISES).
  if (has_submessages) {
    std::vector<const FieldDescriptor*> map_fields;
    self->child_submessages.ForEach(
        [&](const void* key, PyObject* value) {
          Impl::DCheckChildWrapper(self, key, value,
                                   /*is_submessage_map=*/true, lock);
          const FieldDescriptor* fd =
              reinterpret_cast<CMessage*>(value)->parent_field_descriptor;
          if (fd != nullptr && fd->is_map()) {
            map_fields.push_back(fd);
          }
        },
        lock);
    std::sort(map_fields.begin(), map_fields.end(),
              [](const FieldDescriptor* a, const FieldDescriptor* b) {
                return a->number() < b->number();
              });
    map_fields.erase(std::unique(map_fields.begin(), map_fields.end()),
                     map_fields.end());
    for (const FieldDescriptor* field : map_fields) {
      // Calling GetMap() on `other` also syncs DynamicMessage map fields out
      // of STATE_MODIFIED_REPEATED (e.g. after _InternalParse), so that
      // ReflectionOps::Merge() takes the map-to-map merge path instead of
      // transitioning `message`'s map field to STATE_MODIFIED_REPEATED
      // (which would destroy all map values on a later const GetMap() sync).
      auto other_entries = other_reflection->GetMap(other, field);
      if (!other_entries.ok()) {
        PyErr_SetString(PyExc_SystemError,
                        other_entries.status().ToString().c_str());
        return -1;
      }
      if (other_entries->empty()) {
        continue;
      }
      auto entries = reflection->MutableMap(message, field);
      if (!entries.ok()) {
        PyErr_SetString(PyExc_SystemError, entries.status().ToString().c_str());
        return -1;
      }
      for (auto entry : *other_entries) {
        if (auto it = entries->find(entry.key()); it != entries->end()) {
          Py_INCREF(self);
          pending->map_values.push_back({ScopedPythonPtr<CMessage>(self),
                                         it->value().MutableMessageValue()});
        }
      }
    }
  }

  for (const auto& [field, value] : nested_message_fields) {
    if (Impl::CollectReleasesBeforeMerge(
            reinterpret_cast<CMessage*>(value.get()),
            other_reflection->GetMessage(other, field,
                                         factory->message_factory),
            lock, src, pending) < 0) {
      return -1;
    }
  }
  return 0;
}

int Impl::MaybeReleaseBeforeMerge(CMessage* self, const Message& other,
                                  const WriteAccess& lock,
                                  const WriteReadSource* src) {
  PendingMergeReleases pending;
  if (Impl::CollectReleasesBeforeMerge(self, other, lock, src, &pending) < 0) {
    return -1;
  }

  for (const auto& entry : pending.oneof_fields) {
    if (Impl::InternalReleaseFieldByDescriptor(entry.owner.get(), entry.field,
                                               lock, src) < 0) {
      return -1;
    }
  }

  for (const auto& entry : pending.map_values) {
    entry.owner.get()->MaybeReleaseSubMessage(entry.sub, lock,
                                              /*swap_to_new=*/true, src);
  }
  return 0;
}
}  // namespace cmessage

// After a Merge, visit every sub-message that was read-only, and
// eventually update their pointer if the Merge operation modified them.
void CMessage::FixupAfterMerge(const WriteAccess& lock) {
  PyMessageFactory* factory = cmessage::GetFactoryForMessage(this);
  this->composite_fields.ForEach(
      [&](const void* key, PyObject* value) {
        cmessage::Impl::DCheckChildWrapper(this, key, value,
                                           /*is_submessage_map=*/false, lock);
        const FieldDescriptor* descriptor =
            reinterpret_cast<const FieldDescriptor*>(key);
        if (descriptor->is_map()) {
          reinterpret_cast<MapContainer*>(value)->version++;
          return;
        }
        if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE &&
            !descriptor->is_repeated()) {
          CMessage* cmsg = reinterpret_cast<CMessage*>(value);
          if (cmsg->state.Get(lock) != MESSAGE_UNPROMOTED) {
            cmsg->FixupAfterMerge(lock);
            return;
          }
          Message* message = cmessage::AssureWritable(this, lock);
          if (message == nullptr) return;
          const Reflection* reflection = message->GetReflection();
          if (reflection->HasField(*message, descriptor)) {
            // Message used to be a default instance, but is no longer. Get the
            // new pointer and record it.
            Message* mutable_message = reflection->MutableMessage(
                message, descriptor, factory->message_factory);
            cmsg->message.Set(mutable_message, lock);
            cmsg->state.Set(MESSAGE_MUTABLE, lock);
            cmsg->FixupAfterMerge(lock);
          }
        }
      },
      lock);
}

namespace cmessage {

// ---------------------------------------------------------------------
// Making a message writable

Message* Impl::AssureWritable(CMessage* self, const WriteAccess& lock,
                              const WriteReadSource* src) {
  if (self == nullptr) {
    return nullptr;
  }

  switch (self->state.Get(lock)) {
    case MESSAGE_MUTABLE:
      if (self->has_mutable_map_ancestor.Get(lock)) {
        // This call to AssureWritable(parent, lock) ensures we update the
        // whole chain. It is load bearing.
        auto* parent = AssureWritable(self->parent.Get(lock), lock, src);
        if (parent != nullptr && self->parent_field_descriptor != nullptr &&
            self->parent_field_descriptor->is_map()) {
          MakeMapFieldDirty(parent, self->parent_field_descriptor);
        }
      }
      return self->message.Get(lock);
    case MESSAGE_FROZEN:
      if (CheckFrozen(self, lock, "Message is immutable.") < 0) {
        return nullptr;
      }
      return self->message.Get(lock);
    case MESSAGE_UNPROMOTED:
      break;
  }

  CMessage* parent = self->parent.Get(lock);

  // Toplevel messages are never unpromoted instances.
  ABSL_DCHECK(parent);

  Message* parent_message = AssureWritable(parent, lock, src);
  if (parent_message == nullptr) {
    return nullptr;
  }
  // If this message is part of a oneof, there might be a field to release in
  // the parent. Releasing it may detach the WithWriteRead() source, if any.
  if (MaybeReleaseOverlappingOneofField(parent, self->parent_field_descriptor,
                                        lock, src) < 0) {
    return nullptr;
  }

  Message* mutable_message;
  const Message* current_message = self->message.Get(lock);

  if (self->parent_field_descriptor->is_map()) {
    mutable_message = PromoteConstMapValueMessage(
        parent_message, self->parent_field_descriptor, current_message);
    self->has_mutable_map_ancestor.Set(true, lock);
  } else if (self->parent_field_descriptor->is_repeated()) {
    mutable_message = PromoteConstRepeatedMessage(
        parent_message, self->parent_field_descriptor, current_message);
  } else {
    mutable_message = parent_message->GetReflection()->MutableMessage(
        parent_message, self->parent_field_descriptor,
        GetFactoryForMessage(parent)->message_factory);
  }

  if (parent->has_mutable_map_ancestor.Get(lock)) {
    self->has_mutable_map_ancestor.Set(true, lock);
  }

  if (mutable_message == nullptr) {
    return nullptr;
  }

  self->message.Set(mutable_message, lock);
  self->state.Set(MESSAGE_MUTABLE, lock);

  return mutable_message;
}

Message* AssureWritable(CMessage* self, const WriteAccess& lock) {
  return Impl::AssureWritable(self, lock, nullptr);
}

Message* AssureWritable(CMessage* self, const WriteAccess& lock,
                        const WriteReadSource& src) {
  return Impl::AssureWritable(self, lock, &src);
}

// --- Globals:

// Retrieve a C++ FieldDescriptor for an extension handle.
const FieldDescriptor* GetExtensionDescriptor(PyObject* extension) {
  ScopedPyObjectPtr cdescriptor;
  if (!PyObject_TypeCheck(extension, &PyFieldDescriptor_Type)) {
    // Most callers consider extensions as a plain dictionary.  We should
    // allow input which is not a field descriptor, and simply pretend it does
    // not exist.
    PyErr_SetObject(PyExc_KeyError, extension);
    return nullptr;
  }
  return PyFieldDescriptor_AsDescriptor(extension);
}

// If value is a string, convert it into an enum value based on the labels in
// descriptor, otherwise simply return value.  Always returns a new reference.
static PyObject* GetIntegerEnumValue(const FieldDescriptor& descriptor,
                                     PyObject* value) {
  if (PyUnicode_Check(value)) {
    const EnumDescriptor* enum_descriptor = descriptor.enum_type();
    if (enum_descriptor == nullptr) {
      PyErr_SetString(PyExc_TypeError, "not an enum field");
      return nullptr;
    }
    char* enum_label;
    Py_ssize_t size;
    if (PyString_AsStringAndSize(value, &enum_label, &size) < 0) {
      return nullptr;
    }
    const EnumValueDescriptor* enum_value_descriptor =
        enum_descriptor->FindValueByName(absl::string_view(enum_label, size));
    if (enum_value_descriptor == nullptr) {
      PyErr_Format(PyExc_ValueError, "unknown enum label \"%s\"", enum_label);
      return nullptr;
    }
    return PyLong_FromLong(enum_value_descriptor->number());
  }
  Py_INCREF(value);
  return value;
}

void DeleteLastRepeatedWithSize(CMessage* self,
                                const FieldDescriptor* field_descriptor,
                                Py_ssize_t n, const WriteAccess& lock) {
  Message* message = AssureWritable(self, lock);
  if (message == nullptr) return;
  const Reflection* reflection = message->GetReflection();
  ABSL_DCHECK(reflection->FieldSize(*message, field_descriptor) >= n);
  Arena* arena = message->GetArena();
  ABSL_DCHECK_EQ(arena, nullptr)
      << "python protobuf is expected to be allocated from heap";
  for (; n > 0; n--) {
    // It seems that RemoveLast() is less efficient for sub-messages, and
    // the memory is not completely released. Prefer ReleaseLast().
    //
    // To work around a debug hardening (PROTOBUF_FORCE_COPY_IN_RELEASE),
    // explicitly use UnsafeArenaReleaseLast. To not break rare use cases where
    // arena is used, we fallback to ReleaseLast (but ABSL_DCHECK to find/fix
    // it).
    //
    // Note that arena is likely null and ABSL_DCHECK and ReleaseLast might be
    // redundant. The current approach takes extra cautious path not to disrupt
    // production.
    Message* sub_message =
        (arena == nullptr)
            ? reflection->UnsafeArenaReleaseLast(message, field_descriptor)
            : reflection->ReleaseLast(message, field_descriptor);
    // If there is a live weak reference to an item being removed, we "Release"
    // it, and it takes ownership of the message.
    if (!self->MaybeReleaseSubMessage(sub_message, lock, /*swap_to_new=*/false,
                                      /*src=*/nullptr)) {
      // sub_message was not transferred, delete it.
      delete sub_message;
    }
  }
}

// Delete a slice from a repeated field.
// The only way to remove items in C++ protos is to delete the last one,
// so we swap items to move the deleted ones at the end, and then strip the
// sequence.
int DeleteRepeatedField(CMessage* self, const FieldDescriptor* field_descriptor,
                        PyObject* slice, const WriteAccess& lock) {
  Py_ssize_t length, from, to, step, slice_length;
  Message* message = AssureWritable(self, lock);
  if (message == nullptr) return -1;
  const Reflection* reflection = message->GetReflection();
  int min, max;
  length = reflection->FieldSize(*message, field_descriptor);

  if (PySlice_Check(slice)) {
    from = to = step = slice_length = 0;
    if (PySlice_GetIndicesEx(slice, length, &from, &to, &step, &slice_length) ==
        -1) {
      return -1;
    }
    if (slice_length == 0) {
      return 0;
    }
    if (from < to) {
      min = from;
      max = to - 1;
    } else {
      min = to + 1;
      max = from;
    }
  } else {
    from = to = PyLong_AsLong(slice);
    if (from == -1 && PyErr_Occurred()) {
      PyErr_SetString(PyExc_TypeError, "list indices must be integers");
      return -1;
    }

    if (from < 0) {
      from = to = length + from;
    }
    step = 1;
    min = max = from;

    // Range check.
    if (from < 0 || from >= length) {
      PyErr_Format(PyExc_IndexError, "list assignment index out of range");
      return -1;
    }
  }

  Py_ssize_t i = from;
  std::vector<bool> to_delete(length, false);
  while (i >= min && i <= max) {
    to_delete[i] = true;
    i += step;
  }

  // Swap elements so that items to delete are at the end.
  to = 0;
  for (i = 0; i < length; ++i) {
    if (!to_delete[i]) {
      if (i != to) {
        reflection->SwapElements(message, field_descriptor, i, to);
      }
      ++to;
    }
  }

  // Remove items, starting from the end.
  if (field_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
    DeleteLastRepeatedWithSize(self, field_descriptor, length - to, lock);
  } else {
    ABSL_DCHECK_EQ(message->GetArena(), nullptr)
        << "python protobuf is expected to be allocated from heap";
    for (; length > to; length--) {
      reflection->RemoveLast(message, field_descriptor);
    }
  }

  return 0;
}

int CheckRepeatedFieldDeletion(const FieldContainer* container,
                               PyObject* slice) {
  return container->WithRead(-1, [&](const ReadAccess& r) {
    if (CheckFrozen(container->parent.Get(r), r, "Message is immutable.") < 0) {
      return -1;
    }
    const Message* message = container->TargetMessage(r);

    const FieldDescriptor* field_descriptor =
        container->parent_field_descriptor;
    const Reflection* reflection = message->GetReflection();
    Py_ssize_t length = reflection->FieldSize(*message, field_descriptor);

    if (PySlice_Check(slice)) {
      Py_ssize_t from, to, step, slicelength;
      if (PySlice_GetIndicesEx(slice, length, &from, &to, &step,
                               &slicelength) == -1) {
        return -1;
      }
      if (slicelength == 0) {
        return 1;
      }
    } else {
      Py_ssize_t index = PyLong_AsLong(slice);
      if (index == -1 && PyErr_Occurred()) {
        PyErr_SetString(PyExc_TypeError, "list indices must be integers");
        return -1;
      }
      if (index < 0) {
        index = length + index;
      }
      if (index < 0 || index >= length) {
        PyErr_Format(PyExc_IndexError, "list assignment index out of range");
        return -1;
      }
    }

    return 0;
  });
}

int InitWKTOrMerge(const Descriptor* descriptor, PyObject* py_message,
                   PyObject* value) {
  CMessage* cmessage = reinterpret_cast<CMessage*>(py_message);
  if (!cmessage->WithWrite(false, [](const WriteAccess&) { return true; }))
    return -1;
  if (PyObject_TypeCheck(value, CMessage_Type)) {
    ScopedPyObjectPtr merged(MergeFrom(cmessage, value));
    if (merged == nullptr) {
      return -1;
    }
    return 0;
  }
  if (PyDict_Check(value) &&
      (descriptor->well_known_type() == Descriptor::WELLKNOWNTYPE_STRUCT)) {
    ScopedPyObjectPtr ok(PyObject_CallMethod(py_message, "update", "O", value));
    if (ok.get() == nullptr && PyDict_Size(value) == 1) {
      ScopedPyObjectPtr fields_str(PyUnicode_FromString("fields"));
      if (PyDict_Contains(value, fields_str.get())) {
        // Fallback to init as normal message field.
        PyErr_Clear();
        PyObject* tmp = Clear(cmessage, nullptr);
        Py_DECREF(tmp);
        if (InitAttributes(cmessage, nullptr, value) < 0) {
          return -1;
        }
      }
    }
    return 0;
  }

  if (descriptor->well_known_type() != Descriptor::WELLKNOWNTYPE_UNSPECIFIED &&
      PyObject_HasAttrString(py_message, "_internal_assign")) {
    ScopedPyObjectPtr ok(
        PyObject_CallMethod(py_message, "_internal_assign", "O", value));
    if (ok.get() == nullptr) {
      return -1;
    }
    return 0;
  }

  PyErr_Format(PyExc_TypeError,
               "Parameter to initialize message field must be "
               "dict or instance of same class: expected %s got %s.",
               std::string(descriptor->full_name()).c_str(),
               Py_TYPE(value)->tp_name);
  return -1;
}

// Initializes fields of a message. Used in constructors.
int InitAttributes(CMessage* self, PyObject* args, PyObject* kwargs) {
  if (args != nullptr && PyTuple_Size(args) != 0) {
    PyErr_SetString(PyExc_TypeError, "No positional arguments allowed");
    return -1;
  }

  if (kwargs == nullptr) {
    return 0;
  }

  Py_ssize_t pos = 0;
  PyObject* name;
  PyObject* value;
  while (PyDict_Next(kwargs, &pos, &name, &value)) {
    if (!(PyUnicode_Check(name))) {
      PyErr_SetString(PyExc_ValueError, "Field name must be a string");
      return -1;
    }
    ScopedPyObjectPtr property(
        PyObject_GetAttr(reinterpret_cast<PyObject*>(Py_TYPE(self)), name));
    if (property == nullptr ||
        !PyObject_TypeCheck(property.get(), CFieldProperty_Type)) {
      PyErr_Format(PyExc_ValueError, "Protocol message %s has no \"%U\" field.",
                   std::string(self->GetDescriptor()->name()).c_str(), name);
      return -1;
    }
    const FieldDescriptor* descriptor =
        reinterpret_cast<PyMessageFieldProperty*>(property.get())
            ->field_descriptor;
    if (value == Py_None) {
      // field=None is the same as no field at all.
      continue;
    }
    if (descriptor->is_map()) {
      ScopedPyObjectPtr map(GetFieldValue(self, descriptor));
      const FieldDescriptor* value_descriptor =
          descriptor->message_type()->map_value();
      if (value_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
        ScopedPyObjectPtr iter(PyObject_GetIter(value));
        if (iter == nullptr) {
          PyErr_Format(PyExc_TypeError, "Argument %U is not iterable", name);
          return -1;
        }
        ScopedPyObjectPtr next;
        while ((next.reset(PyIter_Next(iter.get()))) != nullptr) {
          ScopedPyObjectPtr source_value(PyObject_GetItem(value, next.get()));
          ScopedPyObjectPtr dest_value(PyObject_GetItem(map.get(), next.get()));
          if (source_value.get() == nullptr || dest_value.get() == nullptr) {
            return -1;
          }
          if (!PyObject_TypeCheck(dest_value.get(), CMessage_Type)) {
            PyErr_Format(PyExc_SystemError,
                         "Unexpectedly, a map of messages contains a "
                         "non-message value: %s",
                         Py_TYPE(dest_value.get())->tp_name);
            return -1;
          }
          CMessage* target_message =
              reinterpret_cast<CMessage*>(dest_value.get());
          if (PyDict_Check(source_value.get())) {
            if (InitAttributes(target_message, nullptr, source_value.get()) <
                0) {
              return -1;
            }
          } else {
            ScopedPyObjectPtr ok(PyObject_CallMethod(
                dest_value.get(), "MergeFrom", "O", source_value.get()));
            if (ok.get() == nullptr) {
              return -1;
            }
          }
        }
      } else {
        ScopedPyObjectPtr ok(
            PyObject_CallMethod(map.get(), "update", "O", value));
        if (ok.get() == nullptr) {
          return -1;
        }
      }
    } else if (descriptor->is_repeated()) {
      ScopedPyObjectPtr container(GetFieldValue(self, descriptor));
      if (container == nullptr) {
        return -1;
      }
      if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
        RepeatedCompositeContainer* rc_container =
            reinterpret_cast<RepeatedCompositeContainer*>(container.get());
        ScopedPyObjectPtr iter(PyObject_GetIter(value));
        if (iter == nullptr) {
          PyErr_Format(PyExc_TypeError, "Value of field '%s' must be iterable",
                       std::string(descriptor->name()).c_str());
          return -1;
        }
        ScopedPyObjectPtr next;
        while ((next.reset(PyIter_Next(iter.get()))) != nullptr) {
          if ((PyDict_Check(next.get())) &&
              (descriptor->message_type()->well_known_type() !=
               Descriptor::WELLKNOWNTYPE_STRUCT)) {
            ScopedPyObjectPtr new_msg(repeated_composite_container::Add(
                rc_container, nullptr, next.get()));
            if (new_msg == nullptr) {
              return -1;
            }
            continue;
          }
          ScopedPyObjectPtr new_msg(repeated_composite_container::Add(
              rc_container, nullptr, nullptr));
          if (new_msg == nullptr) {
            return -1;
          }
          if (InitWKTOrMerge(descriptor->message_type(), new_msg.get(),
                             next.get()) < 0) {
            return -1;
          }
        }
        if (PyErr_Occurred()) {
          // Check to see how PyIter_Next() exited.
          return -1;
        }
      } else if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_ENUM) {
        RepeatedScalarContainer* rs_container =
            reinterpret_cast<RepeatedScalarContainer*>(container.get());
        ScopedPyObjectPtr iter(PyObject_GetIter(value));
        if (iter == nullptr) {
          PyErr_Format(PyExc_TypeError, "Value of field '%s' must be iterable",
                       std::string(descriptor->name()).c_str());
          return -1;
        }
        ScopedPyObjectPtr next;
        while ((next.reset(PyIter_Next(iter.get()))) != nullptr) {
          ScopedPyObjectPtr enum_value(
              GetIntegerEnumValue(*descriptor, next.get()));
          if (enum_value == nullptr) {
            return -1;
          }
          ScopedPyObjectPtr new_msg(repeated_scalar_container::Append(
              rs_container, enum_value.get()));
          if (new_msg == nullptr) {
            return -1;
          }
        }
        if (PyErr_Occurred()) {
          // Check to see how PyIter_Next() exited.
          return -1;
        }
      } else {
        if (ScopedPyObjectPtr(repeated_scalar_container::Extend(
                reinterpret_cast<RepeatedScalarContainer*>(container.get()),
                value)) == nullptr) {
          return -1;
        }
      }
    } else if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
      ScopedPyObjectPtr message(GetFieldValue(self, descriptor));
      if (message == nullptr) {
        return -1;
      }
      CMessage* cmessage = reinterpret_cast<CMessage*>(message.get());
      if (PyDict_Check(value) &&
          (descriptor->message_type()->well_known_type() !=
           Descriptor::WELLKNOWNTYPE_STRUCT)) {
        // Make the message exist even if the dict is empty.
        if (!cmessage->WithWrite(false,
                                 [](const WriteAccess&) { return true; })) {
          return -1;
        }
        if (InitAttributes(cmessage, nullptr, value) < 0) {
          return -1;
        }
      } else {
        if (InitWKTOrMerge(descriptor->message_type(), message.get(), value) <
            0) {
          return -1;
        }
      }
    } else {
      ScopedPyObjectPtr new_val;
      if (descriptor->cpp_type() == FieldDescriptor::CPPTYPE_ENUM) {
        new_val.reset(GetIntegerEnumValue(*descriptor, value));
        if (new_val == nullptr) {
          return -1;
        }
        value = new_val.get();
      }
      if (SetFieldValue(self, descriptor, value) < 0) {
        return -1;
      }
    }
  }
  return 0;
}

}  // namespace cmessage

// Allocates an incomplete Python Message: the caller must fill self->tree,
// self->message, and eventually self->parent.
CMessage* CMessage::NewEmpty(CMessageClass* type) {
  CMessage* self =
      reinterpret_cast<CMessage*>(PyType_GenericAlloc(&type->super.ht_type, 0));
  if (self == nullptr) {
    return nullptr;
  }

  // The object was just allocated and is not yet reachable from any other
  // thread, so its Guarded fields may be initialized quiescently. They are
  // bound to a tree guard when the caller calls InitTreeQuiescent().
  self->InitTreeQuiescent(nullptr);
  self->message.SetQuiescent(nullptr);
  self->parent.SetQuiescent(nullptr);
  self->parent_field_descriptor = nullptr;
  self->state.SetQuiescent(MESSAGE_MUTABLE);
  self->has_mutable_map_ancestor.SetQuiescent(false);

  // Construct the child wrapper maps using placement new.
  new (&self->composite_fields) ChildWrapperMap();
  new (&self->child_submessages) ChildWrapperMap();

  return self;
}

namespace cmessage {

// The __new__ method of Message classes.
// Creates a new C++ message and takes ownership.
CMessage* Impl::NewCMessage(CMessageClass* type) {
  // Retrieve the message descriptor and the default instance (=prototype).
  const Descriptor* message_descriptor = type->message_descriptor;
  if (message_descriptor == nullptr) {
    // This would be very unexpected since the CMessageClass has already
    // been checked.
    PyErr_Format(PyExc_TypeError,
                 "CMessageClass object '%s' has no descriptor.",
                 Py_TYPE(type)->tp_name);
    return nullptr;
  }
  const Message* prototype =
      type->py_message_factory->message_factory->GetPrototype(
          message_descriptor);
  if (prototype == nullptr) {
    PyErr_SetString(PyExc_TypeError,
                    std::string(message_descriptor->full_name()).c_str());
    return nullptr;
  }

  CMessage* self = CMessage::NewEmpty(type);
  if (self == nullptr) {
    return nullptr;
  }
  // `self` is newly allocated and not yet published to other threads.
  MessageTree* tree = new MessageTree();
  // Ensures no arena is used.
  self->message.SetQuiescent(prototype->New(nullptr));
  // This message owns its data.
  self->parent.SetQuiescent(nullptr);
  self->InitTreeQuiescent(tree);
  return self;
}

CMessage* NewCMessage(CMessageClass* type) { return Impl::NewCMessage(type); }

static PyObject* New(PyTypeObject* cls, PyObject* unused_args,
                     PyObject* unused_kwargs) {
  CMessageClass* type = CheckMessageClass(cls);
  if (type == nullptr) {
    return nullptr;
  }
  return reinterpret_cast<PyObject*>(NewCMessage(type));
}

// The __init__ method of Message classes.
// It initializes fields from keywords passed to the constructor.
static int Init(CMessage* self, PyObject* args, PyObject* kwargs) {
  return InitAttributes(self, args, kwargs);
}

// ---------------------------------------------------------------------
// Deallocating a CMessage

void Impl::Dealloc(CMessage* self) {
  if (self->weakreflist) {
    PyObject_ClearWeakRefs(reinterpret_cast<PyObject*>(self));
  }
  // At this point all dependent objects have been removed.
  ABSL_DCHECK(self->child_submessages.IsEmptyQuiescent());
  ABSL_DCHECK(self->composite_fields.IsEmptyQuiescent());
  // Delete using placement delete.
  self->child_submessages.~ChildWrapperMap();
  self->composite_fields.~ChildWrapperMap();

  // tp_dealloc: no other thread can reach this object anymore.
  const Message* message = self->message.GetQuiescent();
  CMessage* parent = self->parent.GetQuiescent();
  if (!parent) {
    // No parent, we own the message and the MessageTree reference.
    delete message;
    if (MessageTree* tree = self->GetTree(); tree != nullptr) {
      tree->Unref();
    }
  } else if (parent->AsPyObject() == Py_None) {
    // Message owned externally: we own the MessageTree reference, but not the
    // message.
    if (MessageTree* tree = self->GetTree(); tree != nullptr) {
      tree->Unref();
    }
    Py_DECREF(self->parent.TakeQuiescent());
  } else {
    // Clear this message from its parent's map. No lock is needed (see
    // ChildWrapperMap): since this message is dying, no other thread can be
    // reparenting it, so `parent` is still its parent.
    if (self->parent_field_descriptor->is_repeated()) {
      parent->child_submessages.EraseIfEqualSelf(message, self->AsPyObject());
    } else {
      parent->composite_fields.EraseIfEqualSelf(self->parent_field_descriptor,
                                                self->AsPyObject());
    }
    // Child messages do not own a reference to MessageTree; the root owns it.
    // Py_DECREF(parent) must be the final operation before tp_free,
    // as it may trigger parent deallocation and free the MessageTree.
    Py_DECREF(self->parent.TakeQuiescent());
  }
  Py_TYPE(self)->tp_free(reinterpret_cast<PyObject*>(self));
}

// ---------------------------------------------------------------------


PyObject* IsInitialized(CMessage* self, PyObject* args) {
  PyObject* errors = nullptr;
  if (!PyArg_ParseTuple(args, "|O", &errors)) {
    return nullptr;
  }
  bool initialized = false;
  if (!self->WithRead(false, [&](const ReadAccess& r) {
        const Message* message = self->TargetMessage(r);
        initialized = message->IsInitialized();
        return true;
      })) {
    return nullptr;
  }
  if (initialized) {
    Py_RETURN_TRUE;
  }
  if (errors != nullptr) {
    ScopedPyObjectPtr initialization_errors(
        FindInitializationErrors(self, nullptr));
    if (initialization_errors == nullptr) {
      return nullptr;
    }
    ScopedPyObjectPtr extend_name(PyUnicode_FromString("extend"));
    if (extend_name == nullptr) {
      return nullptr;
    }
    ScopedPyObjectPtr result(PyObject_CallMethodObjArgs(
        errors, extend_name.get(), initialization_errors.get(), nullptr));
    if (result == nullptr) {
      return nullptr;
    }
  }
  Py_RETURN_FALSE;
}

int HasFieldByDescriptor(CMessage* self,
                         const FieldDescriptor* field_descriptor) {
  return self->WithRead(-1, [&](const ReadAccess& r) -> int {
    const Message* message = self->TargetMessage(r);
    if (!CheckFieldBelongsToMessage(field_descriptor, message)) {
      return -1;
    }
    if (field_descriptor->is_repeated()) {
      PyErr_SetString(PyExc_KeyError,
                      "Field is repeated. A singular method is required.");
      return -1;
    }
    return message->GetReflection()->HasField(*message, field_descriptor);
  });
}

const FieldDescriptor* FindFieldWithOneofs(const Message* message,
                                           absl::string_view field_name,
                                           bool* in_oneof) {
  *in_oneof = false;
  const Descriptor* descriptor = message->GetDescriptor();
  const FieldDescriptor* field_descriptor =
      descriptor->FindFieldByName(field_name);
  if (field_descriptor != nullptr) {
    return field_descriptor;
  }
  const OneofDescriptor* oneof_desc = descriptor->FindOneofByName(field_name);
  if (oneof_desc != nullptr) {
    *in_oneof = true;
    return message->GetReflection()->GetOneofFieldDescriptor(*message,
                                                             oneof_desc);
  }
  return nullptr;
}

bool CheckHasPresence(const FieldDescriptor* field_descriptor, bool in_oneof) {
  auto message_name = std::string(field_descriptor->containing_type()->name());
  if (field_descriptor->is_repeated()) {
    PyErr_Format(
        PyExc_ValueError, "Protocol message %s has no singular \"%s\" field.",
        message_name.c_str(), std::string(field_descriptor->name()).c_str());
    return false;
  }

  if (!field_descriptor->has_presence()) {
    PyErr_Format(PyExc_ValueError,
                 "Can't test non-optional, non-submessage field \"%s.%s\" for "
                 "presence in proto3.",
                 message_name.c_str(),
                 std::string(field_descriptor->name()).c_str());
    return false;
  }

  return true;
}

PyObject* HasField(CMessage* self, PyObject* arg) {
  char* field_name;
  Py_ssize_t size;
  field_name = const_cast<char*>(PyUnicode_AsUTF8AndSize(arg, &size));
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    if (!field_name) {
      PyErr_Format(PyExc_ValueError,
                   "The field name passed to message %s"
                   " is not a str.",
                   std::string(message->GetDescriptor()->name()).c_str());
      return nullptr;
    }

    bool is_in_oneof;
    const FieldDescriptor* field_descriptor = FindFieldWithOneofs(
        message, absl::string_view(field_name, size), &is_in_oneof);
    if (field_descriptor == nullptr) {
      if (!is_in_oneof) {
        PyErr_Format(PyExc_ValueError, "Protocol message %s has no field %s.",
                     std::string(message->GetDescriptor()->name()).c_str(),
                     field_name);
        return nullptr;
      } else {
        Py_RETURN_FALSE;
      }
    }

    if (!CheckHasPresence(field_descriptor, is_in_oneof)) {
      return nullptr;
    }

    if (message->GetReflection()->HasField(*message, field_descriptor)) {
      Py_RETURN_TRUE;
    }

    Py_RETURN_FALSE;
  });
}

PyObject* ClearExtension(CMessage* self, PyObject* extension) {
  const FieldDescriptor* descriptor = GetExtensionDescriptor(extension);
  if (descriptor == nullptr) {
    return nullptr;
  }
  if (ClearFieldByDescriptor(self, descriptor) < 0) {
    return nullptr;
  }
  Py_RETURN_NONE;
}

PyObject* HasExtension(CMessage* self, PyObject* extension) {
  const FieldDescriptor* descriptor = GetExtensionDescriptor(extension);
  if (descriptor == nullptr) {
    return nullptr;
  }
  int has_field = HasFieldByDescriptor(self, descriptor);
  if (has_field < 0) {
    return nullptr;
  } else {
    return PyBool_FromLong(has_field);
  }
}

// ---------------------------------------------------------------------
// Releasing messages
//
// The Python API's ClearField() and Clear() methods behave
// differently than their C++ counterparts.  While the C++ versions
// clears the children, the Python versions detaches the children,
// without touching their content.  This impedance mismatch causes
// some complexity in the implementation, which is captured in this
// section.
//
// When one or multiple fields are cleared we need to:
//
// * Gather all child objects that need to be detached from the message.
//   In composite_fields and child_submessages.
//
// * Create a new Python message of the same kind. Use SwapFields() to move
//   data from the original message.
//
// * Change the parent of all child objects: update their strong reference
//   to their parent, and move their presence in composite_fields and
//   child_submessages.

// ---------------------------------------------------------------------
// Release a composite child of a CMessage

template <typename Vec>
int Impl::InternalReparentFields(CMessage* self, const Vec& messages_to_release,
                                 const Vec& containers_to_release,
                                 const WriteAccess& lock,
                                 const WriteReadSource* src) {
  if (messages_to_release.empty() && containers_to_release.empty()) {
    return 0;
  }

  // Move all the passed sub_messages to another message.
  CMessage* new_message = CMessage::NewEmpty(self->GetMessageClass());
  if (new_message == nullptr) {
    return -1;
  }
  ScopedPyObjectPtr holder(reinterpret_cast<PyObject*>(new_message));
  Message* mutable_new = self->message.Get(lock)->New(nullptr);
  auto move = [&](MessageTree* new_tree, const WriteAccess& new_tree_lock) {
    // new_message was just created and is not yet reachable from any other
    // thread, so it can be initialized quiescently. As the root of new_tree,
    // it owns the tree's initial reference.
    new_message->message.SetQuiescent(mutable_new);
    new_message->InitTreeQuiescent(new_tree);
    std::set<const FieldDescriptor*> fields_to_swap;

    // In case this the removed fields are the last reference to a message,
    // keep a reference.
    Py_INCREF(self);

    for (const auto& to_release_ptr : messages_to_release) {
      CMessage* to_release = reinterpret_cast<CMessage*>(to_release_ptr.get());
      fields_to_swap.insert(to_release->parent_field_descriptor);
      // Reparent. to_release is still bound to self's tree guard here, so
      // its parent field is written with `lock`; MoveToTree() below
      // then moves it to new_tree.
      CMessage* old_parent = to_release->parent.Get(lock);
      Py_INCREF(new_message);
      to_release->parent.Set(new_message, lock);
      Py_DECREF(old_parent);
      const Message* child_msg = to_release->message.Get(lock);
      self->child_submessages.Erase(child_msg, to_release->AsPyObject(), lock);
      new_message->child_submessages.Set(child_msg, to_release->AsPyObject(),
                                         new_tree_lock);
      to_release->MoveToTree(new_tree, lock, new_tree_lock);
    }

    for (const auto& to_release_ptr : containers_to_release) {
      ContainerBase* to_release =
          reinterpret_cast<ContainerBase*>(to_release_ptr.get());
      fields_to_swap.insert(to_release->parent_field_descriptor);
      // Still bound to self's tree guard until moved below.
      CMessage* old_parent = to_release->parent.Get(lock);
      Py_INCREF(new_message);
      to_release->parent.Set(new_message, lock);
      Py_DECREF(old_parent);
      self->composite_fields.Erase(to_release->parent_field_descriptor,
                                   to_release->AsPyObject(), lock);
      new_message->composite_fields.Set(to_release->parent_field_descriptor,
                                        to_release->AsPyObject(),
                                        new_tree_lock);
      if (PyObject_TypeCheck(to_release->AsPyObject(), CMessage_Type)) {
        reinterpret_cast<CMessage*>(to_release)
            ->MoveToTree(new_tree, lock, new_tree_lock);
      } else {
        reinterpret_cast<FieldContainer*>(to_release)
            ->MoveToTree(new_tree, lock, new_tree_lock);
      }
    }

    Message* mutable_self = AssureWritable(self, lock, src);
    if (mutable_self == nullptr) {
      Py_DECREF(self);
      return -1;
    }

    if (mutable_self->GetArena() == mutable_new->GetArena()) {
      MessageReflectionFriend::UnsafeShallowSwapFields(
          mutable_self, mutable_new,
          std::vector<const FieldDescriptor*>(fields_to_swap.begin(),
                                              fields_to_swap.end()));
    } else {
      mutable_self->GetReflection()->SwapFields(
          mutable_self, mutable_new,
          std::vector<const FieldDescriptor*>(fields_to_swap.begin(),
                                              fields_to_swap.end()));
    }

    // This might delete the Python message completely if all children were
    // moved.
    Py_DECREF(self);

    return 0;
  };
  return WithSplitTree(self->GetTree(), lock, src, move);
}

int Impl::InternalReleaseFieldByDescriptor(
    CMessage* self, const FieldDescriptor* field_descriptor,
    const WriteAccess& lock, const WriteReadSource* src) {
  if (!field_descriptor->is_repeated() &&
      field_descriptor->cpp_type() != FieldDescriptor::CPPTYPE_MESSAGE) {
    // Single scalars are not in any cache.
    return 0;
  }
  std::vector<ScopedPyObjectPtr> messages_to_release;
  std::vector<ScopedPyObjectPtr> containers_to_release;
  if (field_descriptor->is_repeated() &&
      field_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
    self->child_submessages.ForEach(
        [&](const void* key, PyObject* value) {
          Impl::DCheckChildWrapper(self, key, value, /*is_submessage_map=*/true,
                                   lock);
          CMessage* child = reinterpret_cast<CMessage*>(value);
          if (child->parent_field_descriptor == field_descriptor) {
            Py_INCREF(value);
            messages_to_release.emplace_back(value);
          }
        },
        lock);
  }

  if (PyObject* value = self->composite_fields.Get(field_descriptor)) {
    Impl::DCheckChildWrapper(self, field_descriptor, value,
                             /*is_submessage_map=*/false, lock);
    containers_to_release.emplace_back(value);
  }

  return Impl::InternalReparentFields(self, messages_to_release,
                                      containers_to_release, lock, src);
}

int ClearFieldByDescriptor(CMessage* self,
                           const FieldDescriptor* field_descriptor,
                           const WriteAccess& w) {
  if (!CheckFieldBelongsToMessage(field_descriptor, self)) {
    return -1;
  }
  if (Impl::InternalReleaseFieldByDescriptor(self, field_descriptor, w,
                                             /*src=*/nullptr) < 0) {
    return -1;
  }
  Message* message = self->TargetMessage(w);
  message->GetReflection()->ClearField(message, field_descriptor);
  return 0;
}

int ClearFieldByDescriptor(CMessage* self,
                           const FieldDescriptor* field_descriptor) {
  if (!CheckFieldBelongsToMessage(field_descriptor, self)) {
    return -1;
  }
  return self->WithWrite(-1, [&](const WriteAccess& w) {
    return ClearFieldByDescriptor(self, field_descriptor, w);
  });
}

PyObject* ClearField(CMessage* self, PyObject* arg) {
  char* field_name;
  Py_ssize_t field_size;
  if (PyString_AsStringAndSize(arg, &field_name, &field_size) < 0) {
    return nullptr;
  }
  return self->WithWrite(nullptr, [&](const WriteAccess& w) -> PyObject* {
    Message* message = self->TargetMessage(w);
    bool is_in_oneof;
    const FieldDescriptor* field_descriptor = FindFieldWithOneofs(
        message, absl::string_view(field_name, field_size), &is_in_oneof);
    if (field_descriptor == nullptr) {
      if (is_in_oneof) {
        // We gave the name of a oneof, and none of its fields are set.
        Py_RETURN_NONE;
      } else {
        PyErr_Format(PyExc_ValueError, "Protocol message has no \"%s\" field.",
                     field_name);
        return nullptr;
      }
    }

    if (ClearFieldByDescriptor(self, field_descriptor, w) < 0) {
      return nullptr;
    }
    Py_RETURN_NONE;
  });
}

int Impl::InternalClear(CMessage* self, const WriteAccess& w,
                        const WriteReadSource* src) {
  // Detach all current fields of this message
  std::vector<ScopedPyObjectPtr> messages_to_release;
  std::vector<ScopedPyObjectPtr> containers_to_release;
  self->child_submessages.ForEach(
      [&](const void* key, PyObject* value) {
        Impl::DCheckChildWrapper(self, key, value, /*is_submessage_map=*/true,
                                 w);
        Py_INCREF(value);
        messages_to_release.emplace_back(value);
      },
      w);
  self->composite_fields.ForEach(
      [&](const void* key, PyObject* value) {
        Impl::DCheckChildWrapper(self, key, value, /*is_submessage_map=*/false,
                                 w);
        Py_INCREF(value);
        containers_to_release.emplace_back(value);
      },
      w);
  if (Impl::InternalReparentFields(self, messages_to_release,
                                   containers_to_release, w, src) < 0) {
    return -1;
  }
  self->TargetMessage(w)->Clear();
  return 0;
}

PyObject* Clear(CMessage* self, PyObject*) {
  return self->WithWrite(nullptr, [&](const WriteAccess& w) -> PyObject* {
    if (Impl::InternalClear(self, w, /*src=*/nullptr) < 0) {
      return nullptr;
    }
    Py_RETURN_NONE;
  });
}

// ---------------------------------------------------------------------

static std::string GetMessageName(CMessage* self) {
  if (self->parent_field_descriptor != nullptr) {
    return std::string(self->parent_field_descriptor->full_name());
  } else {
    return std::string(self->GetDescriptor()->full_name());
  }
}

static PyObject* InternalSerializeToString(CMessage* self, PyObject* args,
                                           PyObject* kwargs,
                                           bool require_initialized) {
  // Parse the "deterministic" kwarg; defaults to False.
  static const char* kwlist[] = {"deterministic", nullptr};
  PyObject* deterministic_obj = Py_None;
  if (!PyArg_ParseTupleAndKeywords(
          args, kwargs, "|O", const_cast<char**>(kwlist), &deterministic_obj)) {
    return nullptr;
  }
  // Preemptively convert to a bool first, so we don't need to back out of
  // allocating memory if this raises an exception.
  // NOTE: This is unused later if deterministic == Py_None, but that's fine.
  int deterministic = PyObject_IsTrue(deterministic_obj);
  if (deterministic < 0) {
    return nullptr;
  }

  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    if (require_initialized && !message->IsInitialized()) {
      ScopedPyObjectPtr errors(FindInitializationErrors(self, nullptr));
      if (errors == nullptr) {
        return nullptr;
      }
      ScopedPyObjectPtr comma(PyUnicode_FromString(","));
      if (comma == nullptr) {
        return nullptr;
      }
      ScopedPyObjectPtr joined(
          PyObject_CallMethod(comma.get(), "join", "O", errors.get()));
      if (joined == nullptr) {
        return nullptr;
      }

      // TODO: this is a (hopefully temporary) hack.  The unit testing
      // infrastructure reloads all pure-Python modules for every test, but not
      // C++ modules (because that's generally impossible:
      // http://bugs.python.org/issue1144263).  But if we cache EncodeError,
      // we'll return the EncodeError from a previous load of the module, which
      // won't match a user's attempt to catch EncodeError.  So we have to look
      // it up again every time.
      ScopedPyObjectPtr message_module(
          PyImport_ImportModule("google.protobuf.message"));
      if (message_module.get() == nullptr) {
        return nullptr;
      }

      ScopedPyObjectPtr encode_error(
          PyObject_GetAttrString(message_module.get(), "EncodeError"));
      if (encode_error.get() == nullptr) {
        return nullptr;
      }
      PyErr_Format(encode_error.get(),
                   "Message %s is missing required fields: %U",
                   GetMessageName(self).c_str(), joined.get());
      return nullptr;
    }

    // Ok, arguments parsed and errors checked, now encode to a string
    const size_t size = message->ByteSizeLong();
    if (size == 0) {
      return PyBytes_FromString("");
    }

    if (size > INT_MAX) {
      PyErr_Format(PyExc_ValueError,
                   "Message %s exceeds maximum protobuf "
                   "size of 2GB: %zu",
                   GetMessageName(self).c_str(), size);
      return nullptr;
    }

    PyObject* result = PyBytes_FromStringAndSize(nullptr, size);
    if (result == nullptr) {
      return nullptr;
    }
    io::ArrayOutputStream out(PyBytes_AS_STRING(result), size);
    io::CodedOutputStream coded_out(&out);
    if (deterministic_obj != Py_None) {
      coded_out.SetSerializationDeterministic(deterministic);
    }
    message->SerializeWithCachedSizes(&coded_out);
    ABSL_CHECK(!coded_out.HadError());
    return result;
  });
}

static PyObject* SerializeToString(CMessage* self, PyObject* args,
                                   PyObject* kwargs) {
  return InternalSerializeToString(self, args, kwargs,
                                   /*require_initialized=*/true);
}

static PyObject* SerializePartialToString(CMessage* self, PyObject* args,
                                          PyObject* kwargs) {
  return InternalSerializeToString(self, args, kwargs,
                                   /*require_initialized=*/false);
}

// Formats proto fields for ascii dumps using python formatting functions where
// appropriate.
class PythonFieldValuePrinter : public TextFormat::FastFieldValuePrinter {
 public:
  // Python has some differences from C++ when printing floating point numbers.
  //
  // 1) Trailing .0 is always printed.
  // 2) (Python2) Output is rounded to 12 digits.
  // 3) (Python3) The full precision of the double is preserved (and Python uses
  //    David M. Gay's dtoa(), when the C++ code uses SimpleDtoa. There are some
  //    differences, but they rarely happen)
  //
  // We override floating point printing with the C-API function for printing
  // Python floats to ensure consistency.
  void PrintFloat(float val,
                  TextFormat::BaseTextGenerator* generator) const override {
    PrintDouble(val, generator);
  }
  void PrintDouble(double val,
                   TextFormat::BaseTextGenerator* generator) const override {
    // This implementation is not highly optimized (it allocates two temporary
    // Python objects) but it is simple and portable.  If this is shown to be a
    // performance bottleneck, we can optimize it, but the results will likely
    // be more complicated to accommodate the differing behavior of double
    // formatting between Python 2 and Python 3.
    //
    // (Though a valid question is: do we really want to make out output
    // dependent on the Python version?)
    ScopedPyObjectPtr py_value(PyFloat_FromDouble(val));
    if (py_value.get() != nullptr) {
      ScopedPyObjectPtr py_str(PyObject_Str(py_value.get()));
      if (py_str.get() != nullptr) {
        const char* str = PyUnicode_AsUTF8(py_str.get());
        if (str != nullptr) {
          generator->PrintString(str);
          return;
        }
      }
    }
    // str(float) is always ASCII, so this is only reachable on a Python-level
    // failure such as MemoryError. Rather than silently dropping the value,
    // clear the error and fall back to the C++ formatting.
    PyErr_Clear();
    TextFormat::FastFieldValuePrinter::PrintDouble(val, generator);
  }
  void PrintString(const std::string& val,
                   TextFormat::BaseTextGenerator* generator) const override {
    TextFormat::Printer::HardenedPrintString(val, generator);
  }
  void PrintBytes(const std::string& val,
                  TextFormat::BaseTextGenerator* generator) const override {
    generator->PrintLiteral("\"");
    if (!val.empty()) {
      generator->PrintString(absl::CEscape(val));
    }
    generator->PrintLiteral("\"");
  }
};

static PyObject* ToStr(CMessage* self) {
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    TextFormat::Printer printer;
    // Passes ownership
    printer.SetDefaultFieldValuePrinter(new PythonFieldValuePrinter());
    printer.SetHideUnknownFields(true);
    std::string output;
    if (!printer.PrintToString(*message, &output)) {
      PyErr_SetString(PyExc_ValueError, "Unable to convert message to str");
      return nullptr;
    }
    return PyUnicode_FromString(output.c_str());
  });
}

PyObject* MergeFrom(CMessage* self, PyObject* arg) {
  if (!PyObject_TypeCheck(arg, CMessage_Type)) {
    PyErr_Format(PyExc_TypeError,
                 "Parameter to MergeFrom() must be instance of same class: "
                 "expected %s got %s.",
                 std::string(self->GetDescriptor()->full_name()).c_str(),
                 Py_TYPE(arg)->tp_name);
    return nullptr;
  }

  const CMessage* other_message = reinterpret_cast<const CMessage*>(arg);
  if (other_message->GetDescriptor() != self->GetDescriptor()) {
    PyErr_Format(
        PyExc_TypeError,
        "Parameter to MergeFrom() must be instance of same class: "
        "expected %s got %s.",
        std::string(self->GetDescriptor()->full_name()).c_str(),
        std::string(other_message->GetDescriptor()->full_name()).c_str());
    return nullptr;
  }
#if !PROTOBUF_PY_FUTURE_SELF_MERGE_RAISES
  bool warn_descendant_src = false;
#endif
  bool ok = self->WithRead(false, [&](const ReadAccess& r) {
    if (CheckFrozen(self, r, "Message is immutable.") < 0) return false;
    if (other_message == self) {
      // Self-merge is not supported (Message::MergeFrom() CHECK-fails). Raise
      // AssertionError, like the pure-Python implementation.
      PyErr_SetString(PyExc_AssertionError,
                      "Cannot merge a message into itself.");
      return false;
    }
    if (HasAncestor(self, other_message, r)) {
      PyErr_SetString(PyExc_AssertionError,
                      "Cannot merge a message into a submessage of itself.");
      return false;
    }
    if (HasAncestor(other_message, self, r)) {
#if PROTOBUF_PY_FUTURE_SELF_MERGE_RAISES
      PyErr_SetString(PyExc_AssertionError,
                      "Cannot merge a submessage into an ancestor of itself.");
      return false;
#else
      warn_descendant_src = true;
#endif
    }
    return true;
  });
  if (!ok) return nullptr;
#if !PROTOBUF_PY_FUTURE_SELF_MERGE_RAISES
  if (warn_descendant_src &&
      PyErr_WarnEx(PyExc_FutureWarning,
                   "Merging a submessage into an ancestor of itself will raise "
                   "AssertionError in a future release.",
                   1) < 0) {
    return nullptr;
  }
#endif
  return CMessage::WithWriteRead(
      self, other_message, nullptr,
      [&](const WriteAccess& w, const ReadAccess& r) -> PyObject* {
        const WriteReadSource src{other_message, r};
        if (Impl::MaybeReleaseBeforeMerge(
                self, *other_message->TargetMessage(r), w, &src) < 0) {
          return nullptr;
        }
        // If releasing a oneof or map entry detached other_message onto a new
        // tree, r now holds that tree's lock (see TreeLockable::WithWriteRead).
        self->TargetMessage(w)->MergeFrom(*other_message->TargetMessage(r));
        // Child message might be lazily created before MergeFrom. Make sure
        // they are mutable at this point if child messages are really created.
        self->FixupAfterMerge(w);
        Py_RETURN_NONE;
      });
}

static PyObject* CopyFrom(CMessage* self, PyObject* arg) {
  if (!PyObject_TypeCheck(arg, CMessage_Type)) {
    PyErr_Format(PyExc_TypeError,
                 "Parameter to CopyFrom() must be instance of same class: "
                 "expected %s got %s.",
                 std::string(self->GetDescriptor()->full_name()).c_str(),
                 Py_TYPE(arg)->tp_name);
    return nullptr;
  }

  const CMessage* other_message = reinterpret_cast<const CMessage*>(arg);

  if (self == other_message) {
    Py_RETURN_NONE;
  }

  if (other_message->GetDescriptor() != self->GetDescriptor()) {
    PyErr_Format(
        PyExc_TypeError,
        "Parameter to CopyFrom() must be instance of same class: "
        "expected %s got %s.",
        std::string(self->GetDescriptor()->full_name()).c_str(),
        std::string(other_message->GetDescriptor()->full_name()).c_str());
    return nullptr;
  }

  bool ok = self->WithRead(false, [&](const ReadAccess& r) {
    if (CheckFrozen(self, r, "Message is immutable.") < 0) return false;
    if (HasAncestor(self, other_message, r)) {
      PyErr_SetString(PyExc_AssertionError,
                      "Cannot copy a message into a submessage of itself.");
      return false;
    }
    return true;
  });
  if (!ok) return nullptr;

  return CMessage::WithWriteRead(
      self, other_message, nullptr,
      [&](const WriteAccess& w, const ReadAccess& r) -> PyObject* {
        // CopyFrom on the message will not clean up self->composite_fields,
        // which can leave us in an inconsistent state, so clear it out here.
        const WriteReadSource src{other_message, r};
        if (Impl::InternalClear(self, w, &src) < 0) {
          return nullptr;
        }
        // If clearing detached other_message (a descendant of self) onto a new
        // tree, r now holds that tree's lock (see TreeLockable::WithWriteRead).
        self->TargetMessage(w)->CopyFrom(*other_message->TargetMessage(r));
        Py_RETURN_NONE;
      });
}

// Provide a method in the module to set allow_oversize_protos to a boolean
// value. This method returns the newly value of allow_oversize_protos.
PyObject* SetAllowOversizeProtos(PyObject* m, PyObject* arg) {
  if (!arg || !PyBool_Check(arg)) {
    PyErr_SetString(PyExc_TypeError,
                    "Argument to SetAllowOversizeProtos must be boolean");
    return nullptr;
  }
  bool allow = PyObject_IsTrue(arg);
  allow_oversize_protos.store(allow, std::memory_order_relaxed);
  if (allow) {
    Py_RETURN_TRUE;
  } else {
    Py_RETURN_FALSE;
  }
}

// Internal test-only hook: must be called single-threaded during test setup
// before spawning worker threads (same contract as
// AccessGuard::SetEnabledInTsanForTesting).
PyObject* InternalForceEnableAccessGuard(PyObject* m, PyObject* unused) {
  AccessGuard::SetEnabledInTsanForTesting(true);
  Py_RETURN_NONE;
}

static PyObject* MergeFromStringImpl(CMessage* self, PyObject* arg,
                                     bool is_cleared) {
  Py_buffer data;
  if (PyObject_GetBuffer(arg, &data, PyBUF_SIMPLE) < 0) {
    return nullptr;
  }
  auto cleanup_data = absl::MakeCleanup([&data] { PyBuffer_Release(&data); });

  return self->WithWrite(nullptr, [&](const WriteAccess& w) -> PyObject* {
    Message* message = self->TargetMessage(w);
    // We parse into a temporary message first to detect oneof switches before
    // modifying the target message. This allows us to release the wrappers
    // for switching oneof fields in the target message before they are deleted
    // by C++ during the merge, preventing use-after-free bugs.
    // We use heap allocation (nullptr arena) for the temporary message so that
    // it is collected immediately after the merge, avoiding wasting arena
    // memory.
    std::unique_ptr<Message> temp_message;
    Message* merge_dst;

    if (is_cleared) {
      // Check that it is really empty.
      ABSL_DCHECK_EQ(message->ByteSizeLong(), 0);
      merge_dst = message;
    } else {
      temp_message.reset(message->New(nullptr));
      merge_dst = temp_message.get();
    }

    PyMessageFactory* factory = GetFactoryForMessage(self);
    int depth = allow_oversize_protos.load(std::memory_order_relaxed)
                    ? INT_MAX
                    : io::CodedInputStream::GetDefaultRecursionLimit();
    const char* ptr;
    internal::ParseContext ctx(
        depth, false, &ptr,
        absl::string_view(static_cast<const char*>(data.buf), data.len));

    ctx.data().pool = factory->pool->pool->get();
    ctx.data().factory = factory->message_factory;

    ptr = merge_dst->_InternalParse(ptr, &ctx);

    if (is_cleared) {
      // If we merged into the final destination, fix up now before we might
      // have an early exit.
      self->FixupAfterMerge(w);
    }

    // Python makes distinction in error message, between a general parse
    // failure and in-correct ending on a terminating tag. Hence we need to be a
    // bit more explicit in our correctness checks.
    if (ptr == nullptr) {
      PyErr_Format(
          DecodeError_class, "Error parsing message with type '%s'",
          std::string(self->GetMessageClass()->message_descriptor->full_name())
              .c_str());
      return nullptr;
    }
    if (ctx.BytesUntilLimit(ptr) < 0) {
      // The parser overshot the limit.
      PyErr_Format(
          DecodeError_class,
          "Error parsing message as the message exceeded the protobuf limit "
          "with type '%s'",
          std::string(self->GetMessageClass()->message_descriptor->full_name())
              .c_str());
      return nullptr;
    }
    // ctx has an explicit limit set (length of string_view), so we have to
    // check we ended at that limit.
    if (!ctx.EndedAtLimit()) {
      PyErr_Format(DecodeError_class,
                   "Unexpected end-group tag: Not all data was converted");
      return nullptr;
    }

    if (!is_cleared) {
      // If we are doing a real merge, release switching oneofs and overwritten
      // map values, merge the object, then do after-merge fixup.

      if (Impl::MaybeReleaseBeforeMerge(self, *temp_message, w,
                                        /*src=*/nullptr) < 0) {
        return nullptr;
      }

      message->MergeFrom(*temp_message);

      // Child message might be lazily created before MergeFrom. Make sure they
      // are mutable at this point if child messages are really created.
      self->FixupAfterMerge(w);
    }

    return PyLong_FromLong(data.len);
  });
}

static PyObject* MergeFromString(CMessage* self, PyObject* arg) {
  return MergeFromStringImpl(self, arg, false);
}

static PyObject* ParseFromString(CMessage* self, PyObject* arg) {
  if (ScopedPyObjectPtr(Clear(self, nullptr)) == nullptr) {
    return nullptr;
  }
  return MergeFromStringImpl(self, arg, true);
}

static PyObject* ByteSize(CMessage* self, PyObject* args) {
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    return PyLong_FromLong(message->ByteSizeLong());
  });
}

static PyObject* SetInParent(CMessage* self, PyObject* args) {
  if (!self->WithWrite(false, [](const WriteAccess&) { return true; }))
    return nullptr;
  Py_RETURN_NONE;
}

static PyObject* WhichOneof(CMessage* self, PyObject* arg) {
  Py_ssize_t name_size;
  char* name_data;
  if (PyString_AsStringAndSize(arg, &name_data, &name_size) < 0) return nullptr;
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    const OneofDescriptor* oneof_desc =
        message->GetDescriptor()->FindOneofByName(
            absl::string_view(name_data, name_size));
    if (oneof_desc == nullptr) {
      PyErr_Format(PyExc_ValueError,
                   "Protocol message has no oneof \"%s\" field.", name_data);
      return nullptr;
    }
    const FieldDescriptor* field_in_oneof =
        message->GetReflection()->GetOneofFieldDescriptor(*message, oneof_desc);
    if (field_in_oneof == nullptr) {
      Py_RETURN_NONE;
    } else {
      const absl::string_view name = field_in_oneof->name();
      return PyUnicode_FromStringAndSize(name.data(), name.size());
    }
  });
}

static PyObject* GetExtensionDict(CMessage* self, void* closure);

static PyObject* ListFields(CMessage* self, PyObject*) {
  std::vector<const FieldDescriptor*> fields;
  if (!self->WithRead(false, [&](const ReadAccess& r) {
        const Message* message = self->TargetMessage(r);
        message->GetReflection()->ListFields(*message, &fields);
        return true;
      })) {
    return nullptr;
  }

  // Normally, the list will be exactly the size of the fields.
  ScopedPyObjectPtr all_fields(PyList_New(fields.size()));
  if (all_fields == nullptr) {
    return nullptr;
  }

  // When there are unknown extensions, the py list will *not* contain
  // the field information.  Thus the actual size of the py list will be
  // smaller than the size of fields.  Set the actual size at the end.
  Py_ssize_t actual_size = 0;
  for (size_t i = 0; i < fields.size(); ++i) {
    ScopedPyObjectPtr t(PyTuple_New(2));
    if (t == nullptr) {
      return nullptr;
    }

    if (fields[i]->is_extension()) {
      ScopedPyObjectPtr extension_field(
          PyFieldDescriptor_FromDescriptor(fields[i]));
      if (extension_field == nullptr) {
        return nullptr;
      }
      // When using the default descriptor pool, avoid exposing extensions that
      // happened to be linked in from C++ but not imported via Python.  This is
      // for consistency with the pure Python implementation.
      if (fields[i]->file()->pool() ==
              GetDefaultDescriptorPool()->pool->get() &&
          fields[i]->message_type() != nullptr &&
          message_factory::GetMessageClass(GetFactoryForMessage(self),
                                           fields[i]->message_type()) ==
              nullptr) {
        PyErr_Clear();
        continue;
      }
      ScopedPyObjectPtr extensions(GetExtensionDict(self, nullptr));
      if (extensions == nullptr) {
        return nullptr;
      }
      // 'extension' reference later stolen by PyTuple_SET_ITEM.
      PyObject* extension =
          PyObject_GetItem(extensions.get(), extension_field.get());
      if (extension == nullptr) {
        return nullptr;
      }
      PyTuple_SET_ITEM(t.get(), 0, extension_field.release());
      // Steals reference to 'extension'
      PyTuple_SET_ITEM(t.get(), 1, extension);
    } else {
      // Normal field
      ScopedPyObjectPtr field_descriptor(
          PyFieldDescriptor_FromDescriptor(fields[i]));
      if (field_descriptor == nullptr) {
        return nullptr;
      }

      PyObject* field_value = GetFieldValue(self, fields[i]);
      if (field_value == nullptr) {
        PyErr_SetString(PyExc_ValueError,
                        std::string(fields[i]->name()).c_str());
        return nullptr;
      }
      PyTuple_SET_ITEM(t.get(), 0, field_descriptor.release());
      PyTuple_SET_ITEM(t.get(), 1, field_value);
    }
    PyList_SET_ITEM(all_fields.get(), actual_size, t.release());
    ++actual_size;
  }
  if (static_cast<size_t>(actual_size) != fields.size() &&
      (PyList_SetSlice(all_fields.get(), actual_size, fields.size(), nullptr) <
       0)) {
    return nullptr;
  }
  return all_fields.release();
}

static PyObject* DiscardUnknownFields(CMessage* self, PyObject*) {
  return self->WithWrite(nullptr, [&](const WriteAccess& w) -> PyObject* {
    Message* message = self->TargetMessage(w);
    message->DiscardUnknownFields();
    Py_RETURN_NONE;
  });
}

PyObject* FindInitializationErrors(CMessage* self, PyObject*) {
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    const Message* message = self->TargetMessage(r);
    std::vector<std::string> errors;
    message->FindInitializationErrors(&errors);

    PyObject* error_list = PyList_New(errors.size());
    if (error_list == nullptr) {
      return nullptr;
    }
    for (size_t i = 0; i < errors.size(); ++i) {
      const std::string& error = errors[i];
      PyObject* error_string =
          PyUnicode_FromStringAndSize(error.c_str(), error.length());
      if (error_string == nullptr) {
        Py_DECREF(error_list);
        return nullptr;
      }
      PyList_SET_ITEM(error_list, i, error_string);
    }
    return error_list;
  });
}

static PyObject* RichCompare(CMessage* self, PyObject* other, int opid) {
  // Only equality comparisons are implemented.
  if (opid != Py_EQ && opid != Py_NE) {
    Py_INCREF(Py_NotImplemented);
    return Py_NotImplemented;
  }

  const Descriptor* self_descriptor = self->GetDescriptor();
  Descriptor::WellKnownType wkt = self_descriptor->well_known_type();
  if ((wkt == Descriptor::WELLKNOWNTYPE_LISTVALUE && PyList_Check(other)) ||
      (wkt == Descriptor::WELLKNOWNTYPE_STRUCT && PyDict_Check(other))) {
    return PyObject_CallMethod(reinterpret_cast<PyObject*>(self),
                               "_internal_compare", "O", other);
  }

  // If other is not a message, this implementation doesn't know how to perform
  // comparisons.
  if (!PyObject_TypeCheck(other, CMessage_Type)) {
    Py_INCREF(Py_NotImplemented);
    return Py_NotImplemented;
  }
  // Otherwise, we have a CMessage whose message we can inspect.
  CMessage* other_cmsg = reinterpret_cast<CMessage*>(other);
  return CMessage::WithReadRead(
      self, other_cmsg, nullptr,
      [&](const ReadAccess& self_r, const ReadAccess& other_r) -> PyObject* {
        const Message* self_msg = self->TargetMessage(self_r);
        const Message* other_msg = other_cmsg->TargetMessage(other_r);
        bool equals = true;
        // If messages don't have the same descriptors, they are not equal.
        if (equals && self_msg->GetDescriptor() != other_msg->GetDescriptor()) {
          equals = false;
        }
        // Check the message contents. Any is compared by its raw type_url and
        // value fields rather than by its unpacked payload, consistent with
        // upb.
        if (equals) {
          google::protobuf::util::MessageDifferencer differencer;
          differencer.set_unpack_any(false);
          equals = differencer.Compare(*self_msg, *other_msg);
        }

        if (equals ^ (opid == Py_EQ)) {
          Py_RETURN_FALSE;
        } else {
          Py_RETURN_TRUE;
        }
      });
}

PyObject* InternalGetScalar(const Message* message,
                            const FieldDescriptor* field_descriptor) {
  const Reflection* reflection = message->GetReflection();

  if (!CheckFieldBelongsToMessage(field_descriptor, message)) {
    return nullptr;
  }

  PyObject* result = nullptr;
  switch (field_descriptor->cpp_type()) {
    case FieldDescriptor::CPPTYPE_INT32: {
      int32_t value = reflection->GetInt32(*message, field_descriptor);
      result = PyLong_FromLong(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_INT64: {
      int64_t value = reflection->GetInt64(*message, field_descriptor);
      result = PyLong_FromLongLong(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_UINT32: {
      uint32_t value = reflection->GetUInt32(*message, field_descriptor);
      result = PyLong_FromSsize_t(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_UINT64: {
      uint64_t value = reflection->GetUInt64(*message, field_descriptor);
      result = PyLong_FromUnsignedLongLong(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_FLOAT: {
      float value = reflection->GetFloat(*message, field_descriptor);
      result = PyFloat_FromDouble(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_DOUBLE: {
      double value = reflection->GetDouble(*message, field_descriptor);
      result = PyFloat_FromDouble(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_BOOL: {
      bool value = reflection->GetBool(*message, field_descriptor);
      result = PyBool_FromLong(value);
      break;
    }
    case FieldDescriptor::CPPTYPE_STRING: {
      std::string scratch;
      const std::string& value =
          reflection->GetStringReference(*message, field_descriptor, &scratch);
      result = ToStringObject(field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_ENUM: {
      int enum_value =
          message->GetReflection()->GetEnumValue(*message, field_descriptor);
      result = PyLong_FromLong(enum_value);
      break;
    }
    default:
      PyErr_Format(PyExc_SystemError,
                   "Getting a value from a field of unknown type %d",
                   field_descriptor->cpp_type());
  }

  return result;
}

}  // namespace cmessage

CMessage* CMessage::GetSubMessage(const FieldDescriptor* field_descriptor,
                                  CMessageClass* message_class,
                                  const ReadAccess& r) {
  const Message* message = this->TargetMessage(r);
  const Reflection* reflection = message->GetReflection();
  CMessage* cmsg = CMessage::NewEmpty(message_class);
  if (cmsg == nullptr) {
    return nullptr;
  }

  // cmsg is newly created and not yet published (the caller adds it to
  // composite_fields while still holding r), so its fields can be set
  // quiescently.
  Py_INCREF(this);
  cmsg->parent.SetQuiescent(this);
  cmsg->parent_field_descriptor = field_descriptor;
  // The new submessage is MESSAGE_UNPROMOTED (or frozen): it is never mutated
  // through this pointer, because AssureWritable() replaces it with a mutable
  // pointer before the first mutation (go/pdlazy-cast).
  cmsg->message.SetQuiescent(
      const_cast<Message*>(  // NOLINT(google3-runtime-proto-const-cast)
          &reflection->GetMessage(
              *message, field_descriptor,
              cmessage::GetFactoryForMessage(this)->message_factory)));
  cmsg->state.SetQuiescent(this->state.Get(r) == MESSAGE_FROZEN
                               ? MESSAGE_FROZEN
                               : MESSAGE_UNPROMOTED);
  cmsg->InitTreeQuiescent(this->GetTree());
  return cmsg;
}

namespace cmessage {

int InternalSetNonOneofScalar(Message* message,
                              const FieldDescriptor* field_descriptor,
                              PyObject* arg) {
  const Reflection* reflection = message->GetReflection();

  if (!CheckFieldBelongsToMessage(field_descriptor, message)) {
    return -1;
  }

  switch (field_descriptor->cpp_type()) {
    case FieldDescriptor::CPPTYPE_INT32: {
      PROTOBUF_CHECK_GET_INT32(arg, value, -1);
      reflection->SetInt32(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_INT64: {
      PROTOBUF_CHECK_GET_INT64(arg, value, -1);
      reflection->SetInt64(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_UINT32: {
      PROTOBUF_CHECK_GET_UINT32(arg, value, -1);
      reflection->SetUInt32(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_UINT64: {
      PROTOBUF_CHECK_GET_UINT64(arg, value, -1);
      reflection->SetUInt64(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_FLOAT: {
      PROTOBUF_CHECK_GET_FLOAT(arg, value, -1);
      reflection->SetFloat(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_DOUBLE: {
      PROTOBUF_CHECK_GET_DOUBLE(arg, value, -1);
      reflection->SetDouble(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_BOOL: {
      PROTOBUF_CHECK_GET_BOOL(arg, value, -1);
      reflection->SetBool(message, field_descriptor, value);
      break;
    }
    case FieldDescriptor::CPPTYPE_STRING: {
      if (!CheckAndSetString(arg, message, field_descriptor, reflection, false,
                             -1)) {
        return -1;
      }
      break;
    }
    case FieldDescriptor::CPPTYPE_ENUM: {
      PROTOBUF_CHECK_GET_INT32(arg, value, -1);
      if (!field_descriptor->legacy_enum_field_treated_as_closed()) {
        reflection->SetEnumValue(message, field_descriptor, value);
      } else {
        const EnumDescriptor* enum_descriptor = field_descriptor->enum_type();
        const EnumValueDescriptor* enum_value =
            enum_descriptor->FindValueByNumber(value);
        if (enum_value != nullptr) {
          reflection->SetEnum(message, field_descriptor, enum_value);
        } else {
          PyErr_Format(PyExc_ValueError, "Unknown enum value: %d", value);
          return -1;
        }
      }
      break;
    }
    default:
      PyErr_Format(PyExc_SystemError,
                   "Setting value to a field of unknown type %d",
                   field_descriptor->cpp_type());
      return -1;
  }

  return 0;
}

int InternalSetScalar(CMessage* self, const FieldDescriptor* field_descriptor,
                      PyObject* arg) {
  return self->WithWrite(-1, [&](const WriteAccess& w) {
    if (!CheckFieldBelongsToMessage(field_descriptor, self->TargetMessage(w))) {
      return -1;
    }

    if (MaybeReleaseOverlappingOneofField(self, field_descriptor, w,
                                          /*src=*/nullptr) < 0) {
      return -1;
    }

    return InternalSetNonOneofScalar(self->TargetMessage(w), field_descriptor,
                                     arg);
  });
}

PyObject* FromString(PyTypeObject* cls, PyObject* serialized) {
  PyObject* py_cmsg =
      PyObject_CallObject(reinterpret_cast<PyObject*>(cls), nullptr);
  if (py_cmsg == nullptr) {
    return nullptr;
  }
  CMessage* cmsg = reinterpret_cast<CMessage*>(py_cmsg);

  ScopedPyObjectPtr py_length(
      MergeFromStringImpl(cmsg, serialized, /*is_cleared=*/true));
  if (py_length == nullptr) {
    Py_DECREF(py_cmsg);
    return nullptr;
  }

  return py_cmsg;
}

PyObject* DeepCopy(CMessage* self, PyObject* arg) {
  PyObject* clone =
      PyObject_CallObject(reinterpret_cast<PyObject*>(Py_TYPE(self)), nullptr);
  if (clone == nullptr) {
    return nullptr;
  }
  if (!PyObject_TypeCheck(clone, CMessage_Type)) {
    Py_DECREF(clone);
    return nullptr;
  }
  if (ScopedPyObjectPtr(MergeFrom(reinterpret_cast<CMessage*>(clone),
                                  reinterpret_cast<PyObject*>(self))) ==
      nullptr) {
    Py_DECREF(clone);
    return nullptr;
  }
  return clone;
}

PyObject* ToUnicode(CMessage* self, PyObject*) {
  // Lazy import to prevent circular dependencies
  ScopedPyObjectPtr text_format(
      PyImport_ImportModule(PROTOBUF_PYTHON_PUBLIC ".text_format"));
  if (text_format == nullptr) {
    return nullptr;
  }
  ScopedPyObjectPtr method_name(PyUnicode_FromString("MessageToString"));
  if (method_name == nullptr) {
    return nullptr;
  }
  Py_INCREF(Py_True);
  ScopedPyObjectPtr encoded(PyObject_CallMethodObjArgs(
      text_format.get(), method_name.get(), self, Py_True, nullptr));
  Py_DECREF(Py_True);
  if (encoded == nullptr) {
    return nullptr;
  }
  PyObject* decoded =
      PyUnicode_FromEncodedObject(encoded.get(), "utf-8", nullptr);
  if (decoded == nullptr) {
    return nullptr;
  }
  return decoded;
}

PyObject* Contains(CMessage* self, PyObject* arg) {
  const Descriptor* descriptor = self->GetDescriptor();
  switch (descriptor->well_known_type()) {
    case Descriptor::WELLKNOWNTYPE_STRUCT: {
      return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
        const Message* message = self->TargetMessage(r);
        // For WKT Struct, check if the key is in the fields.
        const Reflection* reflection = message->GetReflection();
        const FieldDescriptor* map_field =
            descriptor->FindFieldByName("fields");
        const FieldDescriptor* key_field = map_field->message_type()->map_key();
        MapKey map_key;
        std::optional<absl::string_view> key_string =
            CheckString(arg, key_field);
        if (!key_string.has_value()) {
          PyErr_Clear();
          PyErr_SetString(PyExc_TypeError,
                          "The key passed to Struct message must be a str.");
          return nullptr;
        }
        map_key.SetStringValue(*key_string);

        auto map = reflection->GetMap(*message, map_field);
        return PyBool_FromLong(map.ok() && map->contains(map_key));
      });
    }
    case Descriptor::WELLKNOWNTYPE_LISTVALUE: {
      // For WKT ListValue, check if the key is in the items.
      ScopedPyObjectPtr items(PyObject_CallMethod(
          reinterpret_cast<PyObject*>(self), "items", nullptr));
      return PyBool_FromLong(PySequence_Contains(items.get(), arg));
    }
    default:
      // For other messages, check with HasField.
      return HasField(self, arg);
  }
}

// CMessage static methods:
PyObject* _CheckCalledFromGeneratedFile(PyObject* unused,
                                        PyObject* unused_arg) {
  if (!_CalledFromGeneratedFile(1)) {
    PyErr_SetString(PyExc_TypeError,
                    "Descriptors should not be created directly, "
                    "but only retrieved from their parent.");
    return nullptr;
  }
  Py_RETURN_NONE;
}

static PyObject* GetExtensionDict(CMessage* self, void* closure) {
  // If there are extension_ranges, the message is "extendable". Allocate a
  // dictionary to store the extension fields.
  const Descriptor* descriptor = GetMessageDescriptor(Py_TYPE(self));
  if (!descriptor->extension_range_count()) {
    PyErr_SetNone(PyExc_AttributeError);
    return nullptr;
  }
  ExtensionDict* extension_dict = extension_dict::NewExtensionDict(self);
  return reinterpret_cast<PyObject*>(extension_dict);
}

static PyObject* GetUnknownFields(CMessage* self, PyObject*) {
  PyErr_Format(PyExc_NotImplementedError,
               "Please use the add-on feature "
               "unknown_fields.UnknownFieldSet(message) in "
               "unknown_fields.py instead.");
  return nullptr;
}

static PyGetSetDef Getters[] = {
    {"Extensions", (getter)GetExtensionDict, nullptr, "Extension dict"},
    {nullptr},
};

static PyMethodDef Methods[] = {
    {"__deepcopy__", (PyCFunction)DeepCopy, METH_VARARGS,
     "Makes a deep copy of the class."},
    {"__unicode__", (PyCFunction)ToUnicode, METH_NOARGS,
     "Outputs a unicode representation of the message."},
    {"__contains__", (PyCFunction)Contains, METH_O,
     "Checks if a message field is set."},
    {"ByteSize", (PyCFunction)ByteSize, METH_NOARGS,
     "Returns the size of the message in bytes."},
    {"Clear", (PyCFunction)Clear, METH_NOARGS, "Clears the message."},
    {"ClearExtension", (PyCFunction)ClearExtension, METH_O,
     "Clears a message field."},
    {"ClearField", (PyCFunction)ClearField, METH_O, "Clears a message field."},
    {"CopyFrom", (PyCFunction)CopyFrom, METH_O,
     "Copies a protocol message into the current message."},
    {"DiscardUnknownFields", (PyCFunction)DiscardUnknownFields, METH_NOARGS,
     "Discards the unknown fields."},
    {"FindInitializationErrors", (PyCFunction)FindInitializationErrors,
     METH_NOARGS, "Finds unset required fields."},
    {"FromString", (PyCFunction)FromString, METH_O | METH_CLASS,
     "Creates new method instance from given serialized data."},
    {"HasExtension", (PyCFunction)HasExtension, METH_O,
     "Checks if a message field is set."},
    {"HasField", (PyCFunction)HasField, METH_O,
     "Checks if a message field is set."},
    {"IsInitialized", (PyCFunction)IsInitialized, METH_VARARGS,
     "Checks if all required fields of a protocol message are set."},
    {"ListFields", (PyCFunction)ListFields, METH_NOARGS,
     "Lists all set fields of a message."},
    {"MergeFrom", (PyCFunction)MergeFrom, METH_O,
     "Merges a protocol message into the current message."},
    {"MergeFromString", (PyCFunction)MergeFromString, METH_O,
     "Merges a serialized message into the current message."},
    {"ParseFromString", (PyCFunction)ParseFromString, METH_O,
     "Parses a serialized message into the current message."},
    {"SerializePartialToString", (PyCFunction)SerializePartialToString,
     METH_VARARGS | METH_KEYWORDS,
     "Serializes the message to a string, even if it isn't initialized."},
    {"SerializeToString", (PyCFunction)SerializeToString,
     METH_VARARGS | METH_KEYWORDS,
     "Serializes the message to a string, only for initialized messages."},
    {"SetInParent", (PyCFunction)SetInParent, METH_NOARGS,
     "Sets the has bit of the given field in its parent message."},
    {"UnknownFields", (PyCFunction)GetUnknownFields, METH_NOARGS,
     "Parse unknown field set"},
    {"WhichOneof", (PyCFunction)WhichOneof, METH_O,
     "Returns the name of the field set inside a oneof, "
     "or None if no field is set."},

    // Static Methods.
    {"_CheckCalledFromGeneratedFile",
     (PyCFunction)_CheckCalledFromGeneratedFile, METH_NOARGS | METH_STATIC,
     "Raises TypeError if the caller is not in a _pb2.py file."},
    {nullptr, nullptr}};

PyObject* Impl::GetCompositeField(const CMessage* self,
                                  const FieldDescriptor* field_descriptor) {
  return self->composite_fields.Get(field_descriptor);
}

PyObject* GetCompositeField(const CMessage* self,
                            const FieldDescriptor* field_descriptor) {
  return Impl::GetCompositeField(self, field_descriptor);
}

void Impl::SetCompositeField(CMessage* self, const FieldDescriptor* field,
                             PyObject*& value, const ReadAccess& access) {
  self->composite_fields.TrySet(field, value, access);
}

void SetCompositeField(CMessage* self, const FieldDescriptor* field,
                       PyObject*& value, const ReadAccess& access) {
  Impl::SetCompositeField(self, field, value, access);
}

void Impl::SetSubmessage(CMessage* self, CMessage*& submessage,
                         const ReadAccess& access) {
  PyObject* obj = submessage->AsPyObject();
  self->child_submessages.TrySet(submessage->TargetMessage(access), obj,
                                 access);
  submessage = reinterpret_cast<CMessage*>(obj);
}

PyObject* GetAttr(PyObject* pself, PyObject* name) {
  CMessage* self = reinterpret_cast<CMessage*>(pself);
  PyObject* result =
      PyObject_GenericGetAttr(reinterpret_cast<PyObject*>(self), name);
  if (result != nullptr) {
    return result;
  }
  if (!PyErr_ExceptionMatches(PyExc_AttributeError)) {
    return nullptr;
  }

  PyErr_Clear();
  return message_meta::GetClassAttribute(CheckMessageClass(Py_TYPE(self)),
                                         name);
}

// We might've run into a descriptor pool mismatch.
// In that case, we can update the field descriptor directly in the case
// of a direct match.
//
// Returns false (with a Python TypeError set) if `*field_descriptor` does not
// apply to `message`, the C++ message of `self`.
static bool ResolveFieldDescriptor(const CMessage* self, const Message* message,
                                   const FieldDescriptor** field_descriptor) {
  const Descriptor* message_descriptor =
      self->GetMessageClass()->message_descriptor;
  if (message_descriptor != message->GetDescriptor()) {
    if (message_descriptor->full_name() ==
        message->GetDescriptor()->full_name()) {
      message_descriptor = message->GetDescriptor();
      *field_descriptor =
          message_descriptor->FindFieldByName((*field_descriptor)->name());
    }
  }

  if (message->GetDescriptor() != (*field_descriptor)->containing_type()) {
    PyErr_Format(PyExc_TypeError,
                 "descriptor to field '%s' doesn't apply to '%s' object",
                 std::string((*field_descriptor)->full_name()).c_str(),
                 Py_TYPE(self)->tp_name);
    return false;
  }
  return true;
}

PyObject* Impl::GetFieldValue(CMessage* self,
                              const FieldDescriptor* field_descriptor) {
  if (PyObject* value = self->composite_fields.Get(field_descriptor)) {
    return value;
  }

  // Resolve and check field_descriptor against the C++ message, and read the
  // value right away if it is a scalar.
  bool is_scalar = false;
  PyObject* scalar = nullptr;
  if (!self->WithRead(false, [&](const ReadAccess& r) {
        const Message* message = self->TargetMessage(r);
        if (!ResolveFieldDescriptor(self, message, &field_descriptor)) {
          return false;
        }
        is_scalar =
            !field_descriptor->is_repeated() &&
            field_descriptor->cpp_type() != FieldDescriptor::CPPTYPE_MESSAGE;
        if (is_scalar) {
          scalar = InternalGetScalar(message, field_descriptor);
        }
        return true;
      })) {
    return nullptr;
  }
  if (is_scalar) {
    return scalar;
  }

  // Look up the message class first: this may run Python code, so it must not
  // happen while holding the tree lock.
  CMessageClass* message_class = nullptr;  // Borrowed.
  ScopedPyObjectPtr message_class_owner;
  if (field_descriptor->is_map()) {
    const FieldDescriptor* value_type =
        field_descriptor->message_type()->map_value();
    if (value_type->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
      message_class = message_factory::GetMessageClass(
          GetFactoryForMessage(self), value_type->message_type());
      if (message_class == nullptr) return nullptr;
    }
  } else if (field_descriptor->is_repeated()) {
    if (field_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
      message_class = message_factory::GetMessageClass(
          GetFactoryForMessage(self), field_descriptor->message_type());
      if (message_class == nullptr) return nullptr;
    }
  } else if (field_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
    message_class = message_factory::GetOrCreateMessageClass(
        GetFactoryForMessage(self), field_descriptor->message_type());
    message_class_owner.reset(reinterpret_cast<PyObject*>(message_class));
    if (message_class == nullptr) return nullptr;
  } else {
    PyErr_SetString(PyExc_SystemError, "Should never happen");
    return nullptr;
  }

  // Create the wrapper and register it in composite_fields under one read lock.
  // A concurrent detach of self needs the write lock, so it either happens
  // before the wrapper exists, or sees it in composite_fields and moves it to
  // the new tree along with the rest of self's subtree. (Registering after
  // releasing the lock would leave the wrapper on the old tree while its
  // parent moved.)
  return self->WithRead(nullptr, [&](const ReadAccess& r) -> PyObject* {
    ContainerBase* py_container = nullptr;
    if (field_descriptor->is_map()) {
      if (message_class != nullptr) {
        py_container =
            NewMessageMapContainer(self, field_descriptor, message_class);
      } else {
        py_container = NewScalarMapContainer(self, field_descriptor);
      }
    } else if (field_descriptor->is_repeated()) {
      if (message_class != nullptr) {
        py_container = repeated_composite_container::NewContainer(
            self, field_descriptor, message_class);
      } else {
        py_container =
            repeated_scalar_container::NewContainer(self, field_descriptor);
      }
    } else {
      py_container = self->GetSubMessage(field_descriptor, message_class, r);
    }
    if (py_container == nullptr) {
      return nullptr;
    }
    PyObject* value = py_container->AsPyObject();
    // If another thread registered a wrapper first, value is replaced by it.
    SetCompositeField(self, field_descriptor, value, r);
    return value;
  });
}

PyObject* GetFieldValue(CMessage* self,
                        const FieldDescriptor* field_descriptor) {
  return Impl::GetFieldValue(self, field_descriptor);
}

int SetFieldValue(CMessage* self, const FieldDescriptor* field_descriptor,
                  PyObject* value) {
  if (self->GetDescriptor() != field_descriptor->containing_type()) {
    PyErr_Format(PyExc_TypeError,
                 "descriptor to field '%s' doesn't apply to '%s' object",
                 std::string(field_descriptor->full_name()).c_str(),
                 Py_TYPE(self)->tp_name);
    return -1;
  } else if (field_descriptor->is_repeated()) {
    PyErr_Format(PyExc_AttributeError,
                 "Assignment not allowed to repeated "
                 "field \"%s\" in protocol message object.",
                 std::string(field_descriptor->name()).c_str());
    return -1;
  } else if (field_descriptor->cpp_type() == FieldDescriptor::CPPTYPE_MESSAGE) {
    if (field_descriptor->message_type()->well_known_type() !=
        Descriptor::WELLKNOWNTYPE_UNSPECIFIED) {
      ScopedPyObjectPtr sub_message(GetFieldValue(self, field_descriptor));
      if (PyObject_HasAttrString(sub_message.get(), "_internal_assign")) {
        if (!self->WithWrite(false, [](const WriteAccess&) { return true; })) {
          return -1;
        }
        ScopedPyObjectPtr ok(PyObject_CallMethod(
            sub_message.get(), "_internal_assign", "O", value));
        if (ok.get() == nullptr) {
          return -1;
        }
        return 0;
      }
    }
    PyErr_Format(PyExc_AttributeError,
                 "Assignment not allowed to "
                 "field \"%s\" in protocol message object.",
                 std::string(field_descriptor->name()).c_str());
    return -1;
  } else {
    return InternalSetScalar(self, field_descriptor, value);
  }
}

}  // namespace cmessage

void CMessage::AttachQuiescentChild(const FieldDescriptor* field_descriptor,
                                    CMessage* child, const WriteAccess& lock) {
  Message* parent_msg = this->TargetMessage(lock);
  parent_msg->GetReflection()->UnsafeArenaAddAllocatedMessage(
      parent_msg, field_descriptor, child->GetQuiescent());
  MessageTree* old_tree = child->GetTree();
  // child is quiescent (uniquely referenced by this thread, no parent, and
  // hence no live child wrappers, which would hold a reference to it), so no
  // other thread can reach it: its Guarded fields can be written without a
  // token before binding them to this message's tree guard.
  Py_INCREF(this);
  child->parent.SetQuiescent(this);
  child->parent_field_descriptor = field_descriptor;
  child->has_mutable_map_ancestor.SetQuiescent(
      this->has_mutable_map_ancestor.Get(lock));
  child->InitTreeQuiescent(this->GetTree());
  // A standalone child owned the only reference to its tree.
  old_tree->Unref();
  cmessage::Impl::SetSubmessage(this, child, lock);
}

CMessage* CMessage::BuildSubMessageFromPointer(
    const FieldDescriptor* field_descriptor, const Message* sub_message,
    CMessageClass* message_class, MessageMutabilityState state,
    const ReadAccess& access) const {
  // Only the Python-level bookkeeping of this wrapper is modified (the
  // internally synchronized child_submessages cache and refcounts), never the
  // guarded message tree, so this is safe under read access.
  CMessage* self = const_cast<CMessage*>(this);
  if (PyObject* value = self->child_submessages.Get(sub_message)) {
    return reinterpret_cast<CMessage*>(value);
  }

  CMessage* cmsg = CMessage::NewEmpty(message_class);

  if (cmsg == nullptr) {
    return nullptr;
  }
  const MessageMutabilityState this_state = this->state.Get(access);
  const bool this_has_mutable_map_ancestor =
      this->has_mutable_map_ancestor.Get(access);

  // cmsg is newly created and not yet published to other threads (until
  // Impl::SetSubmessage() below), so its fields can be initialized quiescently.
  // sub_message is an element of a repeated or map field of this message. It is
  // only mutated if state is MESSAGE_MUTABLE, in which case the caller obtained
  // it from a mutable (promoted) container (go/pdlazy-cast).
  cmsg->message.SetQuiescent(
      const_cast<Message*>(  // NOLINT(google3-runtime-proto-const-cast)
          sub_message));
  Py_INCREF(self);
  cmsg->parent.SetQuiescent(self);
  cmsg->parent_field_descriptor = field_descriptor;
  cmsg->state.SetQuiescent(this_state == MESSAGE_FROZEN ? MESSAGE_FROZEN
                                                        : state);
  if (state == MESSAGE_MUTABLE) {
    cmsg->has_mutable_map_ancestor.SetQuiescent(this_has_mutable_map_ancestor ||
                                                field_descriptor->is_map());
  }
  cmsg->InitTreeQuiescent(this->GetTree());
  cmessage::Impl::SetSubmessage(self, cmsg, access);
  return cmsg;
}

bool CMessage::MaybeReleaseSubMessage(Message* sub_message,
                                      const WriteAccess& lock, bool swap_to_new,
                                      const WriteReadSource* src) {
  PyObject* value = this->child_submessages.Get(sub_message);
  if (value == nullptr) return false;
  cmessage::Impl::DCheckChildWrapper(this, sub_message, value,
                                     /*is_submessage_map=*/true, lock);
  CMessage* released = reinterpret_cast<CMessage*>(value);

  // The target message will now own its content. `released` is still bound
  // to this tree's guard, so its fields are written with `lock`.
  CMessage* old_parent = released->parent.Get(lock);
  released->parent.Set(nullptr, lock);
  Py_XDECREF(old_parent);
  released->parent_field_descriptor = nullptr;
  released->state.Set(MESSAGE_MUTABLE, lock);
  released->has_mutable_map_ancestor.Set(false, lock);
  // Delete it from the cache.
  this->child_submessages.Erase(sub_message, released->AsPyObject(), lock);
  if (swap_to_new) {
    Message* new_msg = sub_message->New();
    if (sub_message->GetArena() == new_msg->GetArena()) {
      // Preserve child Message* addresses for nested live wrappers even when
      // DebugHardenForceCopyInSwap() is active (e.g. under ASan/TSan).
      sub_message->GetReflection()->UnsafeArenaSwap(sub_message, new_msg);
    } else {
      sub_message->GetReflection()->Swap(sub_message, new_msg);
    }
    sub_message = new_msg;
  }
  released->message.Set(sub_message, lock);
  WithSplitTree(this->GetTree(), lock, src,
                [&](MessageTree* new_tree, const WriteAccess& new_w) {
                  // `released` is now a root, so it owns new_tree's initial
                  // reference.
                  released->MoveToTree(new_tree, lock, new_w);
                });
  // child_submessages->Get returned a new reference.
  Py_DECREF(released);
  return true;
}

void CMessage::DetachSubMessage(Message* sub_message, const WriteAccess& lock) {
  MaybeReleaseSubMessage(sub_message, lock, /*swap_to_new=*/true,
                         /*src=*/nullptr);
}

void CMessage::DetachSubMessage(Message* sub_message, const WriteAccess& lock,
                                const WriteReadSource& src) {
  MaybeReleaseSubMessage(sub_message, lock, /*swap_to_new=*/true, &src);
}

static CMessageClass _CMessage_Type = {{{
    PyVarObject_HEAD_INIT(&_CMessageClass_Type, 0) FULL_MODULE_NAME
    ".CMessage",                          // tp_name
    sizeof(CMessage),                     // tp_basicsize
    0,                                    //  tp_itemsize
    (destructor)cmessage::Impl::Dealloc,  //  tp_dealloc
#if PY_VERSION_HEX < 0x03080000
    nullptr,  // tp_print
#else
    0,  // tp_vectorcall_offset
#endif
    nullptr,                      //  tp_getattr
    nullptr,                      //  tp_setattr
    nullptr,                      //  tp_compare
    (reprfunc)cmessage::ToStr,    //  tp_repr
    nullptr,                      //  tp_as_number
    nullptr,                      //  tp_as_sequence
    nullptr,                      //  tp_as_mapping
    PyObject_HashNotImplemented,  //  tp_hash
    nullptr,                      //  tp_call
    (reprfunc)cmessage::ToStr,    //  tp_str
    cmessage::GetAttr,            //  tp_getattro
    nullptr,                      //  tp_setattro
    nullptr,                      //  tp_as_buffer
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE |
        Py_TPFLAGS_HAVE_VERSION_TAG,     //  tp_flags
    "A ProtocolMessage",                 //  tp_doc
    nullptr,                             //  tp_traverse
    nullptr,                             //  tp_clear
    (richcmpfunc)cmessage::RichCompare,  //  tp_richcompare
    offsetof(CMessage, weakreflist),     //  tp_weaklistoffset
    nullptr,                             //  tp_iter
    nullptr,                             //  tp_iternext
    cmessage::Methods,                   //  tp_methods
    nullptr,                             //  tp_members
    cmessage::Getters,                   //  tp_getset
    nullptr,                             //  tp_base
    nullptr,                             //  tp_dict
    nullptr,                             //  tp_descr_get
    nullptr,                             //  tp_descr_set
    0,                                   //  tp_dictoffset
    (initproc)cmessage::Init,            //  tp_init
    nullptr,                             //  tp_alloc
    cmessage::New,                       //  tp_new
}}};
PyTypeObject* CMessage_Type = &_CMessage_Type.super.ht_type;

// --- Exposing the C proto living inside Python proto to C code:

const Message* (*GetCProtoInsidePyProtoPtr)(PyObject* msg);
Message* (*MutableCProtoInsidePyProtoPtr)(PyObject* msg);

static const Message* GetCProtoInsidePyProtoImpl(PyObject* msg) {
  const Message* message = PyMessage_GetMessagePointer(msg);
  if (message == nullptr) {
    PyErr_Clear();
    return nullptr;
  }
  return message;
}

static Message* MutableCProtoInsidePyProtoImpl(PyObject* msg) {
  Message* message = PyMessage_GetMutableMessagePointer(msg);
  if (message == nullptr) {
    PyErr_Clear();
    return nullptr;
  }
  return message;
}

const Message* PyMessage_GetMessagePointer(PyObject* msg) {
  if (!PyObject_TypeCheck(msg, CMessage_Type)) {
    PyErr_SetString(PyExc_TypeError, "Not a Message instance");
    return nullptr;
  }
  CMessage* cmsg = reinterpret_cast<CMessage*>(msg);
  return cmsg->WithRead(
      nullptr, [&](const ReadAccess& r) { return cmsg->TargetMessage(r); });
}

Message* cmessage::Impl::GetMutableMessagePointer(PyObject* msg) {
  if (!PyObject_TypeCheck(msg, CMessage_Type)) {
    PyErr_SetString(PyExc_TypeError, "Not a Message instance");
    return nullptr;
  }
  CMessage* cmsg = reinterpret_cast<CMessage*>(msg);
  auto check_no_children = [&](const ReadAccess& access) -> bool {

    if (!cmsg->composite_fields.IsEmpty(access) ||
        !cmsg->child_submessages.IsEmpty(access)) {
      // There is currently no way of accurately syncing arbitrary changes to
      // the underlying C++ message back to the CMessage (e.g. removed repeated
      // composite containers). We only allow direct mutation of the underlying
      // C++ message if there is no child data in the CMessage.
      PyErr_SetString(PyExc_ValueError,
                      "Cannot reliably get a mutable pointer "
                      "to a message with extra references");
      return false;
    }
    return true;
  };
  // Check for child wrappers under the write lock *before* AssureWritable()
  // promotes an unpromoted message, avoiding both double-locking and TOCTOU.
  return cmsg->WithWriteIf(
      nullptr, check_no_children,
      [&](const WriteAccess& w) { return cmsg->TargetMessage(w); });
}

Message* PyMessage_GetMutableMessagePointer(PyObject* msg) {
  return cmessage::Impl::GetMutableMessagePointer(msg);
}

// Returns a new reference to the MessageClass to use for message creation.
// - if a PyMessageFactory is passed, use it.
// - Otherwise, if a PyDescriptorPool was created, use its factory.
static CMessageClass* GetMessageClassFromDescriptor(
    const Descriptor* descriptor, PyObject* py_message_factory) {
  PyMessageFactory* factory = nullptr;
  if (py_message_factory == nullptr) {
    PyDescriptorPool* pool =
        GetDescriptorPool_FromPool(descriptor->file()->pool());
    if (pool == nullptr) {
      PyErr_SetString(PyExc_TypeError,
                      "Unknown descriptor pool; C++ users should call "
                      "DescriptorPool_FromPool and keep it alive");
      return nullptr;
    }
    factory = pool->py_message_factory;
  } else if (PyObject_TypeCheck(py_message_factory, &PyMessageFactory_Type)) {
    factory = reinterpret_cast<PyMessageFactory*>(py_message_factory);
  } else {
    PyErr_SetString(PyExc_TypeError, "Expected a MessageFactory");
    return nullptr;
  }

  return message_factory::GetOrCreateMessageClass(factory, descriptor);
}

PyObject* PyMessage_New(const Descriptor* descriptor,
                        PyObject* py_message_factory) {
  CMessageClass* message_class =
      GetMessageClassFromDescriptor(descriptor, py_message_factory);
  if (message_class == nullptr) {
    return nullptr;
  }

  CMessage* self = cmessage::NewCMessage(message_class);
  Py_DECREF(message_class);
  if (self == nullptr) {
    return nullptr;
  }
  return self->AsPyObject();
}

PyObject* cmessage::Impl::NewMessageOwnedExternally(
    Message* message, PyObject* py_message_factory) {
  CMessageClass* message_class = GetMessageClassFromDescriptor(
      message->GetDescriptor(), py_message_factory);
  if (message_class == nullptr) {
    return nullptr;
  }

  CMessage* self = CMessage::NewEmpty(message_class);
  Py_DECREF(message_class);
  if (self == nullptr) {
    return nullptr;
  }
  // self is newly created and not yet published to other threads.
  self->message.SetQuiescent(message);
  Py_INCREF(Py_None);
  self->parent.SetQuiescent(reinterpret_cast<CMessage*>(Py_None));
  self->InitTreeQuiescent(new MessageTree());
  return self->AsPyObject();
}

PyObject* PyMessage_NewMessageOwnedExternally(Message* message,
                                              PyObject* py_message_factory) {
  return cmessage::Impl::NewMessageOwnedExternally(message, py_message_factory);
}

void InitGlobals() {
  // TODO: Check all return values in this function for NULL and propagate
  // the error (MemoryError) on up to result in an import failure.  These should
  // also be freed and reset to NULL during finalization.
  kDESCRIPTOR = PyUnicode_FromString("DESCRIPTOR");
  kMessageFactory = PyUnicode_FromString("message_factory");

  PyObject* dummy_obj = PySet_New(nullptr);
  kEmptyWeakref = PyWeakref_NewRef(dummy_obj, nullptr);
  Py_DECREF(dummy_obj);
}

bool InitProto2MessageModule(PyObject* m) {
  // Initialize types and globals in descriptor.cc
  if (!InitDescriptor()) {
    return false;
  }

  // Initialize types and globals in descriptor_pool.cc
  if (!InitDescriptorPool()) {
    return false;
  }

  // Initialize types and globals in message_factory.cc
  if (!InitMessageFactory()) {
    return false;
  }

  // Initialize constants defined in this file.
  InitGlobals();

  CMessageClass_Type->tp_base = &PyType_Type;
  if (PyType_Ready(CMessageClass_Type) < 0) {
    return false;
  }
  PyModule_AddObject(m, "MessageMeta",
                     reinterpret_cast<PyObject*>(CMessageClass_Type));

  if (PyType_Ready(CMessage_Type) < 0) {
    return false;
  }
  if (PyType_Ready(CFieldProperty_Type) < 0) {
    return false;
  }

  // DESCRIPTOR is set on each protocol buffer message class elsewhere, but set
  // it here as well to document that subclasses need to set it.
  PyDict_SetItem(CMessage_Type->tp_dict, kDESCRIPTOR, Py_None);
  // Invalidate any cached data for the CMessage type.
  // This call is necessary to correctly support Py_TPFLAGS_HAVE_VERSION_TAG,
  // after we have modified CMessage_Type.tp_dict.
  PyType_Modified(CMessage_Type);

  PyModule_AddObject(m, "Message", reinterpret_cast<PyObject*>(CMessage_Type));

  // Initialize Repeated container types.
  {
    if (PyType_Ready(&RepeatedScalarContainer_Type) < 0) {
      return false;
    }

    PyModule_AddObject(
        m, "RepeatedScalarContainer",
        reinterpret_cast<PyObject*>(&RepeatedScalarContainer_Type));

    if (PyType_Ready(&RepeatedCompositeContainer_Type) < 0) {
      return false;
    }

    PyModule_AddObject(
        m, "RepeatedCompositeContainer",
        reinterpret_cast<PyObject*>(&RepeatedCompositeContainer_Type));

    // Register them as MutableSequence.
    ScopedPyObjectPtr collections(PyImport_ImportModule("collections.abc"));
    if (collections == nullptr) {
      return false;
    }
    ScopedPyObjectPtr mutable_sequence(
        PyObject_GetAttrString(collections.get(), "MutableSequence"));
    if (mutable_sequence == nullptr) {
      return false;
    }
    if (ScopedPyObjectPtr(
            PyObject_CallMethod(mutable_sequence.get(), "register", "O",
                                &RepeatedScalarContainer_Type)) == nullptr) {
      return false;
    }
    if (ScopedPyObjectPtr(
            PyObject_CallMethod(mutable_sequence.get(), "register", "O",
                                &RepeatedCompositeContainer_Type)) == nullptr) {
      return false;
    }
  }

  if (PyType_Ready(&PyUnknownFieldSet_Type) < 0) {
    return false;
  }

  PyModule_AddObject(m, "UnknownFieldSet",
                     reinterpret_cast<PyObject*>(&PyUnknownFieldSet_Type));

  if (PyType_Ready(&PyUnknownField_Type) < 0) {
    return false;
  }

  // Initialize Map container types.
  if (!InitMapContainers()) {
    return false;
  }
  PyModule_AddObject(m, "ScalarMapContainer",
                     reinterpret_cast<PyObject*>(ScalarMapContainer_Type));
  PyModule_AddObject(m, "MessageMapContainer",
                     reinterpret_cast<PyObject*>(MessageMapContainer_Type));
  PyModule_AddObject(m, "MapIterator",
                     reinterpret_cast<PyObject*>(&MapIterator_Type));

  if (PyType_Ready(&ExtensionDict_Type) < 0) {
    return false;
  }
  PyModule_AddObject(m, "ExtensionDict",
                     reinterpret_cast<PyObject*>(&ExtensionDict_Type));
  if (PyType_Ready(&ExtensionIterator_Type) < 0) {
    return false;
  }
  PyModule_AddObject(m, "ExtensionIterator",
                     reinterpret_cast<PyObject*>(&ExtensionIterator_Type));

  // Expose the DescriptorPool used to hold all descriptors added from generated
  // pb2.py files.
  // PyModule_AddObject steals a reference.
  Py_INCREF(GetDefaultDescriptorPool());
  PyModule_AddObject(m, "default_pool",
                     reinterpret_cast<PyObject*>(GetDefaultDescriptorPool()));

  PyModule_AddObject(m, "DescriptorPool",
                     reinterpret_cast<PyObject*>(&PyDescriptorPool_Type));
  PyModule_AddObject(m, "Descriptor",
                     reinterpret_cast<PyObject*>(&PyMessageDescriptor_Type));
  PyModule_AddObject(m, "FieldDescriptor",
                     reinterpret_cast<PyObject*>(&PyFieldDescriptor_Type));
  PyModule_AddObject(m, "EnumDescriptor",
                     reinterpret_cast<PyObject*>(&PyEnumDescriptor_Type));
  PyModule_AddObject(m, "EnumValueDescriptor",
                     reinterpret_cast<PyObject*>(&PyEnumValueDescriptor_Type));
  PyModule_AddObject(m, "FileDescriptor",
                     reinterpret_cast<PyObject*>(&PyFileDescriptor_Type));
  PyModule_AddObject(m, "OneofDescriptor",
                     reinterpret_cast<PyObject*>(&PyOneofDescriptor_Type));
  PyModule_AddObject(m, "ServiceDescriptor",
                     reinterpret_cast<PyObject*>(&PyServiceDescriptor_Type));
  PyModule_AddObject(m, "MethodDescriptor",
                     reinterpret_cast<PyObject*>(&PyMethodDescriptor_Type));

  PyObject* enum_type_wrapper =
      PyImport_ImportModule(PROTOBUF_PYTHON_INTERNAL ".enum_type_wrapper");
  if (enum_type_wrapper == nullptr) {
    return false;
  }
  EnumTypeWrapper_class =
      PyObject_GetAttrString(enum_type_wrapper, "EnumTypeWrapper");
  Py_DECREF(enum_type_wrapper);

  PyObject* message_module =
      PyImport_ImportModule(PROTOBUF_PYTHON_PUBLIC ".message");
  if (message_module == nullptr) {
    return false;
  }
  EncodeError_class = PyObject_GetAttrString(message_module, "EncodeError");
  DecodeError_class = PyObject_GetAttrString(message_module, "DecodeError");
  FrozenInstanceError_class =
      PyObject_GetAttrString(message_module, "FrozenInstanceError");
  PythonMessage_class = PyObject_GetAttrString(message_module, "Message");
  Py_DECREF(message_module);

  PyObject* pickle_module = PyImport_ImportModule("pickle");
  if (pickle_module == nullptr) {
    return false;
  }
  PickleError_class = PyObject_GetAttrString(pickle_module, "PickleError");
  Py_DECREF(pickle_module);

  // Override {Get,Mutable}CProtoInsidePyProto.
  GetCProtoInsidePyProtoPtr = GetCProtoInsidePyProtoImpl;
  MutableCProtoInsidePyProtoPtr = MutableCProtoInsidePyProtoImpl;

  return true;
}

}  // namespace python
}  // namespace protobuf
}  // namespace google

#include "google/protobuf/port_undef.inc"
