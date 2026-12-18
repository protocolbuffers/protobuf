// Protocol Buffers - Google's data interchange format
// Copyright 2025 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd

package com.google.protobuf;

import static java.util.concurrent.TimeUnit.SECONDS;

import com.google.protobuf.DescriptorProtos.DescriptorProto;
import com.google.protobuf.DescriptorProtos.EnumDescriptorProto;
import com.google.protobuf.DescriptorProtos.EnumValueDescriptorProto;
import com.google.protobuf.DescriptorProtos.FieldDescriptorProto;
import com.google.protobuf.DescriptorProtos.FileDescriptorProto;
import proto2_unittest.UnittestCustomOptions;
import proto2_unittest.UnittestProto;
import proto2_unittest.UnittestProto.TestAllTypes;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import org.junit.Assert;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

@RunWith(JUnit4.class)
public final class ConcurrentDescriptorsTest {
  public static final int N = 1000;

  static class Worker implements Runnable {
    private final CountDownLatch startSignal;
    private final CountDownLatch doneSignal;
    private final Runnable trigger;

    Worker(CountDownLatch startSignal, CountDownLatch doneSignal, Runnable trigger) {
      this.startSignal = startSignal;
      this.doneSignal = doneSignal;
      this.trigger = trigger;
    }

    @Override
    public void run() {
      try {
        startSignal.await();
        trigger.run();
      } catch (InterruptedException | RuntimeException e) {
        doneSignal.countDown();
        throw new RuntimeException(e); // Rethrow for main thread to handle
      }
      doneSignal.countDown();
    }
  }

  @Test
  public void testSimultaneousStaticInit() throws InterruptedException {
    ExecutorService executor = Executors.newFixedThreadPool(N);
    CountDownLatch startSignal = new CountDownLatch(1);
    CountDownLatch doneSignal = new CountDownLatch(N);
    List<Future<?>> futures = new ArrayList<>(N);
    for (int i = 0; i < N; i++) {
      Future<?> future =
          executor.submit(
              new Worker(
                  startSignal,
                  doneSignal,
                  // Static method invocation triggers static initialization.
                  () -> Assert.assertNotNull(UnittestProto.getDescriptor())));
      futures.add(future);
    }
    startSignal.countDown();
    doneSignal.await();
    System.out.println("Done with all threads...");
    for (int i = 0; i < futures.size(); i++) {
      try {
        futures.get(i).get();
      } catch (ExecutionException e) {
        Assert.fail("Thread " + i + " failed with:" + e.getMessage());
      }
    }
    executor.shutdown();
  }

  @Test
  public void testSimultaneousFeatureAccess() throws InterruptedException {
    ExecutorService executor = Executors.newFixedThreadPool(N);
    CountDownLatch startSignal = new CountDownLatch(1);
    CountDownLatch doneSignal = new CountDownLatch(N);
    List<Future<?>> futures = new ArrayList<>(N);
    for (int i = 0; i < N; i++) {
      Future<?> future =
          executor.submit(
              new Worker(
                  startSignal,
                  doneSignal,
                  // hasPresence() uses the [field_presence] feature.
                  () ->
                      Assert.assertTrue(
                          TestAllTypes.getDescriptor()
                              .findFieldByName("optional_int32")
                              .hasPresence())));
      futures.add(future);
    }
    startSignal.countDown();
    doneSignal.await();
    System.out.println("Done with all threads...");
    for (int i = 0; i < futures.size(); i++) {
      try {
        futures.get(i).get();
      } catch (ExecutionException e) {
        Assert.fail("Thread " + i + " failed with:" + e.getMessage());
      }
    }
    executor.shutdown();
  }

  @Test
  public void testSimultaneousSmallEnumValueAccess() throws Exception {
    runSimultaneousEnumValueAccess(4);
  }

  @Test
  public void testSimultaneousLargeEnumValueAccess() throws Exception {
    runSimultaneousEnumValueAccess(24);
  }

  @Test
  public void testSimultaneousEnumValueAccessAndResolveFeatures() throws Exception {
    FileDescriptorProto proto = buildFreshEnumFileProto("ResolveRaceEnum", 20, "VAL_19");
    Descriptors.FileDescriptor file =
        Descriptors.FileDescriptor.internalBuildGeneratedFileFrom(
            new String[] {new String(proto.toByteArray(), StandardCharsets.ISO_8859_1)},
            new Descriptors.FileDescriptor[0]);
    Descriptors.EnumDescriptor enumDescriptor = file.findEnumTypeByName("ResolveRaceEnum");
    int threadCount = 16;
    ExecutorService executor = Executors.newFixedThreadPool(threadCount);
    try {
      CountDownLatch startSignal = new CountDownLatch(1);
      CountDownLatch doneSignal = new CountDownLatch(threadCount);
      List<Future<Descriptors.EnumValueDescriptor>> futures = new ArrayList<>(threadCount);
      for (int i = 0; i < threadCount; i++) {
        final int idx = i;
        futures.add(
            executor.submit(() -> {
              try {
                startSignal.await();
                if (idx == 0) {
                  file.resolveAllFeaturesImmutable();
                }
                return enumDescriptor.findValueByName("VAL_19");
              } finally {
                doneSignal.countDown();
              }
            }));
      }
      startSignal.countDown();
      Assert.assertTrue("Workers timed out", doneSignal.await(30, SECONDS));
      Descriptors.EnumValueDescriptor expected = enumDescriptor.getValue(19);
      for (Future<Descriptors.EnumValueDescriptor> future : futures) {
        Assert.assertSame(expected, future.get(10, SECONDS));
      }
      Assert.assertNotNull(expected.getFeatures());
    } finally {
      executor.shutdownNow();
    }
  }

  @Test
  public void testSimultaneousEnumValueAccessAndUpdateFileDescriptor() throws Exception {
    FileDescriptorProto.Builder proto =
        buildFreshEnumFileProto("UpdateRaceEnum", 20, "VAL_19").toBuilder();
    proto
        .getEnumTypeBuilder(0)
        .getValueBuilder(19)
        .getOptionsBuilder()
        .setExtension(UnittestCustomOptions.enumValueOpt1, 42);
    FileDescriptorProto unparsed =
        FileDescriptorProto.parseFrom(
            proto.build().toByteString(), ExtensionRegistry.getEmptyRegistry());
    Descriptors.FileDescriptor file =
        Descriptors.FileDescriptor.buildFrom(unparsed, new Descriptors.FileDescriptor[0]);
    Descriptors.EnumDescriptor enumDescriptor = file.findEnumTypeByName("UpdateRaceEnum");
    ExtensionRegistry registry = ExtensionRegistry.newInstance();
    registry.add(UnittestCustomOptions.enumValueOpt1);

    int threadCount = 16;
    ExecutorService executor = Executors.newFixedThreadPool(threadCount);
    try {
      CountDownLatch startSignal = new CountDownLatch(1);
      CountDownLatch doneSignal = new CountDownLatch(threadCount);
      List<Future<Descriptors.EnumValueDescriptor>> futures = new ArrayList<>(threadCount);
      for (int i = 0; i < threadCount; i++) {
        final int idx = i;
        futures.add(
            executor.submit(() -> {
              try {
                startSignal.await();
                if (idx == 0) {
                  Descriptors.FileDescriptor.internalUpdateFileDescriptor(file, registry);
                }
                return enumDescriptor.findValueByNumber(19);
              } finally {
                doneSignal.countDown();
              }
            }));
      }
      startSignal.countDown();
      Assert.assertTrue("Workers timed out", doneSignal.await(30, SECONDS));
      Descriptors.EnumValueDescriptor expected = enumDescriptor.getValue(19);
      for (Future<Descriptors.EnumValueDescriptor> future : futures) {
        Assert.assertSame(expected, future.get(10, SECONDS));
      }
      Assert.assertEquals(
          Integer.valueOf(42),
          expected.getOptions().getExtension(UnittestCustomOptions.enumValueOpt1));
    } finally {
      executor.shutdownNow();
    }
  }

  private static FileDescriptorProto buildFreshEnumFileProto(
      String name, int valueCount, String defaultValueName) {
    EnumDescriptorProto.Builder enumProto = EnumDescriptorProto.newBuilder().setName(name);
    for (int i = 0; i < valueCount; i++) {
      enumProto.addValue(EnumValueDescriptorProto.newBuilder().setName("VAL_" + i).setNumber(i));
    }
    return FileDescriptorProto.newBuilder()
        .setName(name + ".proto")
        .setPackage("concurrent_test")
        .setSyntax("proto2")
        .addEnumType(enumProto)
        .addMessageType(
            DescriptorProto.newBuilder()
                .setName("Holder")
                .addField(
                    FieldDescriptorProto.newBuilder()
                        .setName("explicit_default")
                        .setNumber(1)
                        .setLabel(FieldDescriptorProto.Label.LABEL_OPTIONAL)
                        .setType(FieldDescriptorProto.Type.TYPE_ENUM)
                        .setTypeName(".concurrent_test." + name)
                        .setDefaultValue(defaultValueName)))
        .build();
  }

  private static Descriptors.FileDescriptor buildFreshEnumFile(
      String name, int valueCount, String defaultValueName)
      throws Descriptors.DescriptorValidationException {
    return Descriptors.FileDescriptor.buildFrom(
        buildFreshEnumFileProto(name, valueCount, defaultValueName),
        new Descriptors.FileDescriptor[0]);
  }

  private static void runSimultaneousEnumValueAccess(int valueCount) throws Exception {
    final int targetIndex = valueCount - 1;
    // Freshly constructed non-interned String.
    final String targetName = "VAL_" + targetIndex;
    final String enumName = "FreshEnum" + valueCount;
    final Descriptors.FileDescriptor file = buildFreshEnumFile(enumName, valueCount, targetName);
    final Descriptors.EnumDescriptor enumDescriptor = file.findEnumTypeByName(enumName);
    final Descriptors.FieldDescriptor defaultField =
        file.findMessageTypeByName("Holder").findFieldByName("explicit_default");
    final String expectedFullName = "concurrent_test." + enumName + "." + targetName;
    // Do not touch enumDescriptor values before starting workers so threads race lazy creation.
    ExecutorService executor = Executors.newFixedThreadPool(N);
    try {
      CountDownLatch startSignal = new CountDownLatch(1);
      CountDownLatch doneSignal = new CountDownLatch(N);
      List<Future<Descriptors.EnumValueDescriptor>> futures = new ArrayList<>(N);
      for (int i = 0; i < N; i++) {
        final int idx = i;
        Future<Descriptors.EnumValueDescriptor> future =
            executor.submit(() -> {
              try {
                startSignal.await();
                Descriptors.EnumValueDescriptor value;
                if (idx % 4 == 0) {
                  value = enumDescriptor.findValueByName(targetName);
                } else if (idx % 4 == 1) {
                  value = enumDescriptor.getValue(targetIndex);
                } else if (idx % 4 == 2) {
                  value = enumDescriptor.findValueByNumber(targetIndex);
                } else {
                  value = (Descriptors.EnumValueDescriptor) defaultField.getDefaultValue();
                }
                Assert.assertNotNull(value);
                Assert.assertEquals(expectedFullName, value.getFullName());
                Assert.assertNull(enumDescriptor.findValueByName("MISSING"));
                return value;
              } finally {
                doneSignal.countDown();
              }
            });
        futures.add(future);
      }
      startSignal.countDown();
      Assert.assertTrue("Workers timed out", doneSignal.await(30, SECONDS));
      Descriptors.EnumValueDescriptor first = null;
      for (int i = 0; i < futures.size(); i++) {
        try {
          Descriptors.EnumValueDescriptor result = futures.get(i).get(10, SECONDS);
          if (first == null) {
            first = result;
          } else {
            Assert.assertSame(first, result);
          }
        } catch (ExecutionException e) {
          throw new AssertionError("Thread " + i + " failed", e.getCause());
        }
      }
    } finally {
      executor.shutdownNow();
    }
  }
}
