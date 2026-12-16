#region Copyright notice and license
// Protocol Buffers - Google's data interchange format
// Copyright 2008 Google Inc.  All rights reserved.
//
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file or at
// https://developers.google.com/open-source/licenses/bsd
#endregion

using Google.Protobuf.Reflection;
using Google.Protobuf.TestProtos;
using NUnit.Framework;
using Pb;
using System;
using static Google.Protobuf.Reflection.FeatureSet.Types;

namespace Google.Protobuf.Test.Reflection;

public class FeatureSetDescriptorTest
{
    // Just selectively test a couple of hard-coded examples. This isn't meant to be exhaustive,
    // and we don't expect to add new tests for later editions unless there's a production code change.

    [Test]
    public void Proto2Defaults()
    {
        // Note: additional fixed features may be added in future Editions (features which
        // have a value set to match preexisting proto2 behavior), so this is not an exhaustive
        // list of all proto2 defaults.
        var actualDefaults = FeatureSetDescriptor.GetEditionDefaults(Edition.Proto2).Proto;
        Assert.AreEqual(EnumType.Closed, actualDefaults.EnumType);
        Assert.AreEqual(FieldPresence.Explicit, actualDefaults.FieldPresence);
        Assert.AreEqual(JsonFormat.LegacyBestEffort, actualDefaults.JsonFormat);
        Assert.AreEqual(MessageEncoding.LengthPrefixed, actualDefaults.MessageEncoding);
        Assert.AreEqual(RepeatedFieldEncoding.Expanded, actualDefaults.RepeatedFieldEncoding);
        Assert.AreEqual(Utf8Validation.None, actualDefaults.Utf8Validation);
    }

    [Test]
    public void Proto3Defaults()
    {
        // Note: additional fixed features may be added in future Editions (features which
        // have a value set to match preexisting proto2 behavior), so this is not an exhaustive
        // list of all proto2 defaults.
        var actualDefaults = FeatureSetDescriptor.GetEditionDefaults(Edition.Proto3).Proto;
        Assert.AreEqual(EnumType.Open, actualDefaults.EnumType);
        Assert.AreEqual(FieldPresence.Implicit, actualDefaults.FieldPresence);
        Assert.AreEqual(JsonFormat.Allow, actualDefaults.JsonFormat);
        Assert.AreEqual(MessageEncoding.LengthPrefixed, actualDefaults.MessageEncoding);
        Assert.AreEqual(RepeatedFieldEncoding.Packed, actualDefaults.RepeatedFieldEncoding);
        Assert.AreEqual(Utf8Validation.Verify, actualDefaults.Utf8Validation);
    }

    [Test]
    public void MaxSupportedEdition()
    {
        // This should be the last piece of code to be changed when updating the C# runtime to support
        // a new edition. It should only be changed when you're sure that all the features in the new
        // edition are supported. Just changing the configuration for feature set default generation
        // will *advertise* that we support the new edition, but that isn't sufficient.
        Edition maxSupportedEdition = Edition._2026;

        // These lines should not need to be changed.
        FeatureSetDescriptor.GetEditionDefaults(maxSupportedEdition);
        Edition invalidEdition = (Edition) (maxSupportedEdition + 1);
        Assert.Throws<ArgumentOutOfRangeException>(() => FeatureSetDescriptor.GetEditionDefaults(invalidEdition));
    }

    [Test]
    public void UnknownFields_DiscardedAndDoNotGrowCache()
    {
        var fileProto = new FileDescriptorProto
        {
            Name = "test.proto",
            Edition = Edition._2023,
            Syntax = "editions",
            Options = new FileOptions
            {
                Features = new FeatureSet { FieldPresence = FieldPresence.Implicit }
            }
        };
        var expected = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() })[0].Features;
        int cacheCount = FeatureSetDescriptor.CacheCount;

        for (int i = 0; i < 5; i++)
        {
            var dirtyFeatures = new FeatureSet { FieldPresence = FieldPresence.Implicit };
            dirtyFeatures.MergeFrom(new TestAllTypes { OneofString = $"payload-{i}" }.ToByteArray());
            fileProto.Options.Features = dirtyFeatures;

            var file = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() })[0];
            Assert.AreSame(expected, file.Features);
            Assert.AreEqual(expected.Proto.ToByteString(), file.Features.Proto.ToByteString());
        }

        Assert.AreEqual(cacheCount, FeatureSetDescriptor.CacheCount);
    }

    [Test]
    public void NonCSharpExtensions_DroppedFromCacheAndPreservedInToProto()
    {
        var registry = new ExtensionRegistry { UnittestFeaturesExtensions.Test };
        var fileProto = new FileDescriptorProto
        {
            Name = "test.proto",
            Edition = Edition._2023,
            Syntax = "editions",
            Options = new FileOptions { Features = new FeatureSet() }
        };
        var expected = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() }, registry)[0].Features;
        int cacheCount = FeatureSetDescriptor.CacheCount;

        for (int i = 0; i < 5; i++)
        {
            var value = (EnumFeature)(1 + i);
            var ext = new TestFeatures { MultipleFeature = value };
            ext.MergeFrom(new TestAllTypes { OneofString = $"ext-{i}" }.ToByteArray());
            var features = new FeatureSet();
            features.SetExtension(UnittestFeaturesExtensions.Test, ext);
            fileProto.Options.Features = features;

            var file = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() }, registry)[0];
            Assert.AreSame(expected, file.Features);
            Assert.IsFalse(file.Features.Proto.HasExtension(UnittestFeaturesExtensions.Test));
            Assert.AreEqual(value, file.ToProto().Options.Features.GetExtension(UnittestFeaturesExtensions.Test).MultipleFeature);
        }

        Assert.AreEqual(cacheCount, FeatureSetDescriptor.CacheCount);
    }

    [Test]
    public void CSharpFeatures_PreservedAndCleanedInCache()
    {
        var registry = new ExtensionRegistry { CSharpFeaturesExtensions.Csharp };
        var clean = new FeatureSet();
        clean.SetExtension(CSharpFeaturesExtensions.Csharp, new CSharpFeatures { NullableReferenceTypes = true });
        var fileProto = new FileDescriptorProto
        {
            Name = "test.proto",
            Edition = Edition._2026,
            Syntax = "editions",
            Options = new FileOptions { Features = clean }
        };

        var withRegistry = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() }, registry)[0];
        int cacheCount = FeatureSetDescriptor.CacheCount;

        var withoutRegistry = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() })[0];
        Assert.AreSame(withRegistry.Features, withoutRegistry.Features);
        Assert.IsTrue(withoutRegistry.Features.Proto.GetExtension(CSharpFeaturesExtensions.Csharp).NullableReferenceTypes);

        for (int i = 0; i < 5; i++)
        {
            var dirtyCSharp = new CSharpFeatures { NullableReferenceTypes = true };
            dirtyCSharp.MergeFrom(new TestAllTypes { OneofString = $"nested-{i}" }.ToByteArray());
            var dirty = new FeatureSet();
            dirty.SetExtension(CSharpFeaturesExtensions.Csharp, dirtyCSharp);
            fileProto.Options.Features = dirty;

            var file = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() }, registry)[0];
            Assert.AreSame(withRegistry.Features, file.Features);
            Assert.AreEqual(withRegistry.Features.Proto.ToByteString(), file.Features.Proto.ToByteString());
        }

        Assert.AreEqual(cacheCount, FeatureSetDescriptor.CacheCount);
    }

    [Test]
    public void ChildDescriptorsWithNonCSharpFeatures_ReuseParentFeatures()
    {
        var registry = new ExtensionRegistry { UnittestFeaturesExtensions.Test };
        var messageFeatures = new FeatureSet();
        messageFeatures.SetExtension(UnittestFeaturesExtensions.Test, new TestFeatures { MultipleFeature = EnumFeature.Value3 });
        var fieldFeatures = new FeatureSet();
        fieldFeatures.SetExtension(UnittestFeaturesExtensions.Test, new TestFeatures { MultipleFeature = EnumFeature.Value4 });

        var fileProto = new FileDescriptorProto
        {
            Name = "child_non_csharp_features.proto",
            Package = "proto2_unittest",
            Edition = Edition._2023,
            Syntax = "editions",
            MessageType =
            {
                new DescriptorProto
                {
                    Name = "TestMessage",
                    Options = new MessageOptions { Features = messageFeatures },
                    Field =
                    {
                        new FieldDescriptorProto
                        {
                            Name = "test_field",
                            Number = 1,
                            Type = FieldDescriptorProto.Types.Type.Int32,
                            Label = FieldDescriptorProto.Types.Label.Optional,
                            Options = new FieldOptions { Features = fieldFeatures }
                        }
                    }
                }
            }
        };

        int cacheCount = FeatureSetDescriptor.CacheCount;
        var file = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() }, registry)[0];
        var message = file.MessageTypes[0];
        var field = message.Fields.InFieldNumberOrder()[0];

        Assert.AreSame(file.Features, message.Features);
        Assert.AreSame(message.Features, field.Features);
        Assert.IsFalse(message.Features.Proto.HasExtension(UnittestFeaturesExtensions.Test));
        Assert.AreEqual(cacheCount, FeatureSetDescriptor.CacheCount);
    }

    [Test]
    public void UnrecognizedEnumValues_ClearedBeforeMergeAndDoNotGrowCache()
    {
        var fileProto = new FileDescriptorProto
        {
            Name = "test.proto",
            Edition = Edition._2023,
            Syntax = "editions",
            Options = new FileOptions
            {
                Features = new FeatureSet { MessageEncoding = MessageEncoding.Delimited }
            }
        };
        var expected = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() })[0].Features;
        int cacheCount = FeatureSetDescriptor.CacheCount;

        for (int i = 0; i < 5; i++)
        {
            fileProto.Options.Features = new FeatureSet
            {
                MessageEncoding = MessageEncoding.Delimited,
                FieldPresence = (FieldPresence)(999 + i),
                DefaultSymbolVisibility = (VisibilityFeature.Types.DefaultSymbolVisibility)(999 + i),
            };

            var file = FileDescriptor.BuildFromByteStrings(new[] { fileProto.ToByteString() })[0];
            Assert.AreSame(expected, file.Features);
            Assert.AreEqual(FieldPresence.Explicit, file.Features.FieldPresence);
            Assert.AreEqual(MessageEncoding.Delimited, file.Features.MessageEncoding);
            Assert.AreEqual((FieldPresence)(999 + i), file.ToProto().Options.Features.FieldPresence);
        }

        Assert.AreEqual(cacheCount, FeatureSetDescriptor.CacheCount);
    }
}
