// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf.kotlin

import kotlin.concurrent.Volatile

/**
 * A simple wrapper around a [List] with an extra generic parameter that can be used to disambiguate
 * extension methods.
 *
 * <p>This class is used by Kotlin protocol buffer extensions, and its constructor is public only
 * because generated message code is in a different compilation unit. Others should not use this
 * class directly in any way.
 */
@Suppress("unused") // the unused type parameter
class DslList<E, P : DslProxy> : List<E> {
  private val delegateSupplier: (() -> List<E>)?
  // null means uncomputed; an empty list is a valid memoized value.
  @Volatile
  @field:Suppress("AvoidNullableCollections")
  private var memoizedDelegate: List<E>?

  @OnlyForUseByGeneratedProtoCode
  constructor(delegate: List<E>) {
    this.delegateSupplier = null
    this.memoizedDelegate = delegate
  }

  @OnlyForUseByGeneratedProtoCode
  constructor(delegateSupplier: () -> List<E>) {
    this.delegateSupplier = delegateSupplier
    this.memoizedDelegate = null
  }

  private val delegate: List<E>
    get() {
      var result = memoizedDelegate
      if (result == null) {
        // Use `?.invoke()!!` rather than `!!.invoke()` so that a supplier violating its nullness
        // contract (e.g., a Java Function0 returning null) throws NullPointerException before
        // updating memoizedDelegate.
        result = delegateSupplier?.invoke()!!
        memoizedDelegate = result
      }
      return result
    }

  override val size: Int
    get() = delegate.size

  override fun isEmpty(): Boolean = delegate.isEmpty()

  override fun contains(element: E): Boolean = delegate.contains(element)

  override fun containsAll(elements: Collection<E>): Boolean = delegate.containsAll(elements)

  override fun get(index: Int): E = delegate[index]

  override fun indexOf(element: E): Int = delegate.indexOf(element)

  override fun lastIndexOf(element: E): Int = delegate.lastIndexOf(element)

  override fun subList(fromIndex: Int, toIndex: Int): List<E> = delegate.subList(fromIndex, toIndex)

  override fun iterator(): Iterator<E> = UnmodifiableIterator(delegate.iterator())

  override fun listIterator(): ListIterator<E> = UnmodifiableListIterator(delegate.listIterator())

  override fun listIterator(index: Int): ListIterator<E> =
    UnmodifiableListIterator(delegate.listIterator(index))

  override fun equals(other: Any?): Boolean = delegate == other

  override fun hashCode(): Int = delegate.hashCode()

  override fun toString(): String = delegate.toString()
}

// TODO: investigate making this an inline class
