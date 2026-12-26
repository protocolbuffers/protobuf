# Protocol Buffers - Google's data interchange format
# Copyright 2008 Google Inc.  All rights reserved.
#
# Use of this source code is governed by a BSD-style
# license that can be found in the LICENSE file or at
# https://developers.google.com/open-source/licenses/bsd

module Google
  module Protobuf
    module MessageExts

      #this is only called in jruby; mri loades the ClassMethods differently
      def self.included(klass)
        klass.extend(ClassMethods)
      end

      module ClassMethods
      end

      def to_json(options = {})
        unless options.is_a?(Hash)
          if options.respond_to?(:to_h)
            options = options.to_h
          end
          unless options.is_a?(Hash)
            raise ArgumentError, "Expected hash arguments."
          end
        end

        max_nesting = options.fetch(:max_nesting, nil)
        unless max_nesting.nil?
          unless options.fetch(:recursion_limit, nil).nil?
            raise ArgumentError, "Cannot specify both max_nesting and recursion_limit."
          end
          if max_nesting
            unless max_nesting.is_a?(Integer) && max_nesting >= 0
              raise ArgumentError, "Expected non-negative integer for max_nesting."
            end
            options = options.merge(recursion_limit: max_nesting) if max_nesting > 0
          end
        end

        self.class.encode_json(self, options)
      end

      def to_proto(options = {})
        self.class.encode(self, options)
      end

      def to_hash
        self.to_h
      end

    end
    class AbstractMessage
      include MessageExts
      extend MessageExts::ClassMethods
    end
    private_constant :AbstractMessage
  end
end
