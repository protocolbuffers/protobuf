<?php

require_once('test_base.php');
require_once('test_util.php');

use Foo\TestEnum;
use Foo\TestMessage;
use Foo\TestMessage\Sub;
use Foo\TestPackedMessage;
use Google\Protobuf\Any;
use Google\Protobuf\BytesValue;
use Google\Protobuf\Int32Value;
use Google\Protobuf\Internal\CodedInputStream;
use Google\Protobuf\Internal\DescriptorPool;
use Google\Protobuf\Internal\FileDescriptor;
use Google\Protobuf\Internal\FileDescriptorProto;
use Google\Protobuf\Internal\FileDescriptorSet;
use Google\Protobuf\Internal\GPBDecodeException;
use Google\Protobuf\Internal\GPBLabel;
use Google\Protobuf\Internal\GPBType;
use Google\Protobuf\Internal\GPBWire;
use Google\Protobuf\Internal\CodedOutputStream;
use Google\Protobuf\Internal\Message;
use Google\Protobuf\Internal\RawInputStream;
use Google\Protobuf\ListValue;
use Google\Protobuf\Struct;
use Google\Protobuf\Value;

/**
 * Please note, this test is only intended to be run without the protobuf C
 * extension.
 */
class PhpImplementationTest extends TestBase
{
    private $orig_level;

    /**
     * Avoid calling setUp, which has void return type (not avalialbe in php7.0).
     * @before
     */
    public function skipTestsForExtension()
    {
        if (extension_loaded('protobuf')) {
            $this->markTestSkipped();
        }
    }

    /**
     * @before
     */
    public function setErrorLevel()
    {
        $this->orig_level = error_reporting();
    }

    /**
     * @after
     */
    public function restoreErrorLevel()
    {
        error_reporting($this->orig_level);
    }

    public function testReadInt32()
    {
        $value = null;

        // Positive number.
        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readInt32($input, $value);
        $this->assertSame(1, $value);

        // Negative number.
        $input = new CodedInputStream(hex2bin("ffffffff0f"));
        GPBWire::readInt32($input, $value);
        $this->assertSame(-1, $value);

        // Discard overflow bits.
        $input = new CodedInputStream(hex2bin("ffffffff7f"));
        GPBWire::readInt32($input, $value);
        $this->assertSame(-1, $value);
    }

    public function testReadUint32()
    {
        $value = null;

        // Positive number.
        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readUint32($input, $value);
        $this->assertSame(1, $value);

        // Max uint32.
        $input = new CodedInputStream(hex2bin("ffffffff0f"));
        GPBWire::readUint32($input, $value);
        $this->assertSame(-1, $value);

        // Discard overflow bits.
        $input = new CodedInputStream(hex2bin("ffffffff7f"));
        GPBWire::readUint32($input, $value);
        $this->assertSame(-1, $value);
    }

    public function testReadInt64()
    {
        $value = null;

        // Positive number.
        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readInt64($input, $value);
        $this->assertEquals(1, $value);

        // Negative number.
        $input = new CodedInputStream(hex2bin("ffffffffffffffffff01"));
        GPBWire::readInt64($input, $value);
        $this->assertEquals(-1, $value);

        // Discard overflow bits.
        $input = new CodedInputStream(hex2bin("ffffffffffffffffff0f"));
        GPBWire::readInt64($input, $value);
        $this->assertEquals(-1, $value);
    }

    public function testReadUint64()
    {
        $value = null;

        // Positive number.
        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readUint64($input, $value);
        $this->assertEquals(1, $value);

        // Negative number.
        $input = new CodedInputStream(hex2bin("FFFFFFFFFFFFFFFFFF01"));
        GPBWire::readUint64($input, $value);
        $this->assertEquals(-1, $value);

        // Discard overflow bits.
        $input = new CodedInputStream(hex2bin("FFFFFFFFFFFFFFFFFF0F"));
        GPBWire::readUint64($input, $value);
        $this->assertEquals(-1, $value);
    }

    public function testReadSint32()
    {
        $value = null;

        $input = new CodedInputStream(hex2bin("00"));
        GPBWire::readSint32($input, $value);
        $this->assertSame(0, $value);

        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readSint32($input, $value);
        $this->assertSame(-1, $value);

        $input = new CodedInputStream(hex2bin("02"));
        GPBWire::readSint32($input, $value);
        $this->assertSame(1, $value);
    }

    public function testReadSint64()
    {
        $value = null;

        $input = new CodedInputStream(hex2bin("00"));
        GPBWire::readSint64($input, $value);
        $this->assertEquals(0, $value);

        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readSint64($input, $value);
        $this->assertEquals(-1, $value);

        $input = new CodedInputStream(hex2bin("02"));
        GPBWire::readSint64($input, $value);
        $this->assertEquals(1, $value);
    }

    public function testReadFixed32()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("12345678"));
        GPBWire::readFixed32($input, $value);
        $this->assertSame(0x78563412, $value);
    }

    public function testReadFixed64()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("1234567812345678"));
        GPBWire::readFixed64($input, $value);
        if (PHP_INT_SIZE == 4) {
            $this->assertSame("8671175386481439762", $value);
        } else {
            $this->assertSame(0x7856341278563412, $value);
        }
    }

    public function testReadSfixed32()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("12345678"));
        GPBWire::readSfixed32($input, $value);
        $this->assertSame(0x78563412, $value);
    }

    public function testReadFloat()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("0000803F"));
        GPBWire::readFloat($input, $value);
        $this->assertSame(1.0, $value);
    }

    public function testReadBool()
    {
        $value = null;

        $input = new CodedInputStream(hex2bin("00"));
        GPBWire::readBool($input, $value);
        $this->assertSame(false, $value);

        $input = new CodedInputStream(hex2bin("01"));
        GPBWire::readBool($input, $value);
        $this->assertSame(true, $value);
    }

    public function testReadDouble()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("000000000000F03F"));
        GPBWire::readDouble($input, $value);
        $this->assertSame(1.0, $value);
    }

    public function testReadSfixed64()
    {
        $value = null;
        $input = new CodedInputStream(hex2bin("1234567812345678"));
        GPBWire::readSfixed64($input, $value);
        if (PHP_INT_SIZE == 4) {
            $this->assertSame("8671175386481439762", $value);
        } else {
            $this->assertSame(0x7856341278563412, $value);
        }
    }

    public function testZigZagEncodeDecode()
    {
        $this->assertSame(0, GPBWire::zigZagEncode32(0));
        $this->assertSame(1, GPBWire::zigZagEncode32(-1));
        $this->assertSame(2, GPBWire::zigZagEncode32(1));
        $this->assertSame(3, GPBWire::zigZagEncode32(-2));
        $this->assertSame(0x7FFFFFFE, GPBWire::zigZagEncode32(0x3FFFFFFF));
        // Currently this generates a warning so we suppress it. In PHP 9, this will be promoted to an error and the tests should be removed.
        // https://wiki.php.net/rfc/warnings-php-8-5#casting_out_of_range_floats_to_int
        error_reporting($this->orig_level & ~E_WARNING);
        $this->assertSame(0x7FFFFFFF, GPBWire::zigZagEncode32(0xC0000000));
        $this->assertSame(-2, GPBWire::zigZagDecode32(3));
        $this->assertSame(0x7FFFFFFF,  GPBWire::zigZagDecode32(0xFFFFFFFE));
        error_reporting($this->orig_level);
        $this->assertSame(0x7FFFFFFF, GPBWire::zigZagEncode32(-1073741824));

        $this->assertSame(0,  GPBWire::zigZagDecode32(0));
        $this->assertSame(-1, GPBWire::zigZagDecode32(1));
        $this->assertSame(1,  GPBWire::zigZagDecode32(2));
        $this->assertSame(0x3FFFFFFF,  GPBWire::zigZagDecode32(0x7FFFFFFE));
        $this->assertSame(-1073741824, GPBWire::zigZagDecode32(0x7FFFFFFF));
        $this->assertSame((int)-2147483648,GPBWire::zigZagDecode32(0xFFFFFFFF));

        if (PHP_INT_SIZE == 4) {
            // Currently this generates a warning so we suppress it. In PHP 9, this will be promoted to an error and the test should be removed.
            // https://wiki.php.net/rfc/warnings-php-8-5#casting_out_of_range_floats_to_int
            error_reporting($this->orig_level & ~E_WARNING);
            $this->assertSame(-2, GPBWire::zigZagEncode32(0x7FFFFFFF));
            error_reporting($this->orig_level);
            $this->assertSame(-1, GPBWire::zigZagEncode32(0x80000000));
            $this->assertSame('0', GPBWire::zigZagEncode64(0));
            $this->assertSame('1', GPBWire::zigZagEncode64(-1));
            $this->assertSame('2', GPBWire::zigZagEncode64(1));
            $this->assertSame('3', GPBWire::zigZagEncode64(-2));
            $this->assertSame(
                '2147483646',  // 0x7FFFFFE
                GPBWire::zigZagEncode64(0x3FFFFFFF));
            $this->assertSame(
                '2147483647',  // 0x7FFFFFF
                GPBWire::zigZagEncode64(-1073741824));  // 0xFFFFFFFFC0000000
            $this->assertSame(
                '4294967294',                           // 0xFFFFFFFE
                GPBWire::zigZagEncode64(2147483647));   // 0x7FFFFFFF
            $this->assertSame(
                '4294967295',                           // 0xFFFFFFFF
                GPBWire::zigZagEncode64(-2147483648));  // 0xFFFFFFFF80000000
            $this->assertSame(
                '18446744073709551614',  // 0xFFFFFFFFFFFFFFFE
                                         // 0x7FFFFFFFFFFFFFFF
                GPBWire::zigZagEncode64("9223372036854775807"));
            $this->assertSame(
                '18446744073709551615',  // 0xFFFFFFFFFFFFFFFF
                                         // 0x8000000000000000
                GPBWire::zigZagEncode64("-9223372036854775808"));

            $this->assertSame('0', GPBWire::zigZagDecode64(0));
            $this->assertSame('-1', GPBWire::zigZagDecode64(1));
            $this->assertSame('1', GPBWire::zigZagDecode64(2));
            $this->assertSame('-2', GPBWire::zigZagDecode64(3));
        } else {
            $this->assertSame(4294967294, GPBWire::zigZagEncode32(0x7FFFFFFF));
            $this->assertSame(4294967295, GPBWire::zigZagEncode32(0x80000000));
            $this->assertSame(0, GPBWire::zigZagEncode64(0));
            $this->assertSame(1, GPBWire::zigZagEncode64(-1));
            $this->assertSame(2, GPBWire::zigZagEncode64(1));
            $this->assertSame(3, GPBWire::zigZagEncode64(-2));
            $this->assertSame(0x7FFFFFFE, GPBWire::zigZagEncode64(0x3FFFFFFF));
            $this->assertSame(
                0x7FFFFFFF,
                GPBWire::zigZagEncode64(-1073741824));  // 0xFFFFFFFFC0000000
            $this->assertSame(
                0xFFFFFFFE,
                GPBWire::zigZagEncode64(0x7FFFFFFF));
            $this->assertSame(
                0xFFFFFFFF,
                GPBWire::zigZagEncode64(-2147483648));  // 0xFFFFFFFF80000000
            $this->assertSame(
                -2,  // 0xFFFFFFFFFFFFFFFE
                GPBWire::zigZagEncode64(0x7FFFFFFFFFFFFFFF));
            $this->assertSame(
                -1,  // 0xFFFFFFFFFFFFFFFF
                GPBWire::zigZagEncode64(0x8000000000000000));

            $this->assertSame(0, GPBWire::zigZagDecode64(0));
            $this->assertSame(-1, GPBWire::zigZagDecode64(1));
            $this->assertSame(1, GPBWire::zigZagDecode64(2));
            $this->assertSame(-2, GPBWire::zigZagDecode64(3));
        }

        // Round trip
        $this->assertSame(0, GPBWire::zigZagDecode32(GPBWire::zigZagEncode32(0)));
        $this->assertSame(1, GPBWire::zigZagDecode32(GPBWire::zigZagEncode32(1)));
        $this->assertSame(-1, GPBWire::zigZagDecode32(GPBWire::zigZagEncode32(-1)));
        $this->assertSame(14927,
                      GPBWire::zigZagDecode32(GPBWire::zigZagEncode32(14927)));
        $this->assertSame(-3612,
                      GPBWire::zigZagDecode32(GPBWire::zigZagEncode32(-3612)));
    }

    public function testDecode()
    {
        $m = new TestMessage();
        $m->mergeFromString(TestUtil::getGoldenTestMessage());
        TestUtil::assertTestMessage($m);

        $this->assertTrue(true);
    }

    public function testDescriptorDecode()
    {
        $file_desc_set = new FileDescriptorSet();
        $file_desc_set->mergeFromString(hex2bin(
            "0a3b0a12746573745f696e636c7564652e70726f746f120362617222180a" .
            "0b54657374496e636c75646512090a0161180120012805620670726f746f33"));

        $this->assertSame(1, sizeof($file_desc_set->getFile()));

        $file_desc = $file_desc_set->getFile()[0];
        $this->assertSame("test_include.proto", $file_desc->getName());
        $this->assertSame("bar", $file_desc->getPackage());
        $this->assertSame(0, sizeof($file_desc->getDependency()));
        $this->assertSame(1, sizeof($file_desc->getMessageType()));
        $this->assertSame(0, sizeof($file_desc->getEnumType()));
        $this->assertSame("proto3", $file_desc->getSyntax());

        $desc = $file_desc->getMessageType()[0];
        $this->assertSame("TestInclude", $desc->getName());
        $this->assertSame(1, sizeof($desc->getField()));
        $this->assertSame(0, sizeof($desc->getNestedType()));
        $this->assertSame(0, sizeof($desc->getEnumType()));
        $this->assertSame(0, sizeof($desc->getOneofDecl()));

        $field = $desc->getField()[0];
        $this->assertSame("a", $field->getName());
        $this->assertSame(1, $field->getNumber());
        $this->assertSame(GPBLabel::OPTIONAL, $field->getLabel());
        $this->assertSame(GPBType::INT32, $field->getType());
    }

    public function testPackageNameLimits()
    {
        $valid_packages = [
            str_repeat('a', 511),
            implode('.', array_fill(0, 65, 'a')),
        ];
        foreach ($valid_packages as $i => $pkg) {
            $file_proto = new FileDescriptorProto();
            $file_proto->setName("valid_{$i}.proto");
            $file_proto->setPackage($pkg);
            $file_desc = FileDescriptor::buildFromProto($file_proto);
            $this->assertSame($pkg, $file_desc->getPackage());

            $file_desc_set = new FileDescriptorSet();
            $file_desc_set->setFile([$file_proto]);
            $pool = new DescriptorPool();
            $pool->internalAddGeneratedFile($file_desc_set->serializeToString());
        }

        $invalid_packages = [
            [str_repeat('a', 512), 'maximum length of 511 bytes'],
            [implode('.', array_fill(0, 66, 'a')), 'maximum of 64 periods'],
        ];
        foreach ($invalid_packages as $i => [$pkg, $expected_msg]) {
            $file_proto = new FileDescriptorProto();
            $file_proto->setName("invalid_{$i}.proto");
            $file_proto->setPackage($pkg);
            $file_desc_set = new FileDescriptorSet();
            $file_desc_set->setFile([$file_proto]);
            $pool = new DescriptorPool();
            $threw = false;
            try {
                $pool->internalAddGeneratedFile($file_desc_set->serializeToString());
            } catch (\Exception $e) {
                $threw = true;
                $this->assertStringContainsString($expected_msg, $e->getMessage());
            }
            $this->assertTrue($threw, "Expected exception for invalid package {$i}");
        }
    }

    public function testReadVarint64()
    {
        $var = 0;

        // Empty buffer.
        $input = new CodedInputStream(hex2bin(''));
        $this->assertFalse($input->readVarint64($var));

        // varints which are >10 bytes long aren't allowed
        $input = new CodedInputStream(hex2bin('8080808080808080808001'));
        $this->assertFalse($input->readVarint64($var));

        // 10-byte varint with high bits set in the 10th byte.
        // Bits above bit 0 in the 10th byte are discarded.
        $input = new CodedInputStream(hex2bin('87808080808080808002'));
        $this->assertTrue($input->readVarint64($var));
        if (PHP_INT_SIZE == 4) {
            $this->assertSame('7', $var);
        } else {
            $this->assertSame(7, $var);
        }

        // Corrupted varint.
        $input = new CodedInputStream(hex2bin('808080'));
        $this->assertFalse($input->readVarint64($var));

        // Normal case.
        $input = new CodedInputStream(hex2bin('808001'));
        $this->assertTrue($input->readVarint64($var));
        if (PHP_INT_SIZE == 4) {
            $this->assertSame('16384', $var);
        } else {
            $this->assertSame(16384, $var);
        }
        $this->assertFalse($input->readVarint64($var));

        // Read two varint.
        $input = new CodedInputStream(hex2bin('808001808002'));
        $this->assertTrue($input->readVarint64($var));
        if (PHP_INT_SIZE == 4) {
            $this->assertSame('16384', $var);
        } else {
            $this->assertSame(16384, $var);
        }
        $this->assertTrue($input->readVarint64($var));
        if (PHP_INT_SIZE == 4) {
            $this->assertSame('32768', $var);
        } else {
            $this->assertSame(32768, $var);
        }
        $this->assertFalse($input->readVarint64($var));

        // Read 64 testing
        $testVals = array(
            '10'                 => '0a000000000000000000',
            '100'                => '64000000000000000000',
            '800'                => 'a0060000000000000000',
            '6400'               => '80320000000000000000',
            '70400'              => '80a60400000000000000',
            '774400'             => '80a22f00000000000000',
            '9292800'            => '8098b704000000000000',
            '74342400'           => '80c0b923000000000000',
            '743424000'          => '8080bfe2020000000000',
            '8177664000'         => '8080b5bb1e0000000000',
            '65421312000'        => '8080a8dbf30100000000',
            '785055744000'       => '8080e0c7ec1600000000',
            '9420668928000'      => '808080dd969202000000',
            '103627358208000'    => '808080fff9c717000000',
            '1139900940288000'   => '808080f5bd9783020000',
            '13678811283456000'  => '808080fce699a6180000',
            '109430490267648000' => '808080e0b7ceb1c20100',
            '984874412408832000' => '808080e0f5c1bed50d00',
        );

        foreach ($testVals as $original => $encoded) {
            $input = new CodedInputStream(hex2bin($encoded));
            $this->assertTrue($input->readVarint64($var));
            $this->assertEquals($original, $var);
        }
    }

    public function testReadVarint32()
    {
        $var = 0;

        // Empty buffer.
        $input = new CodedInputStream(hex2bin(''));
        $this->assertFalse($input->readVarint32($var));

        // The largest varint is 10 bytes long.
        $input = new CodedInputStream(hex2bin('8080808080808080808001'));
        $this->assertFalse($input->readVarint32($var));

        // Corrupted varint.
        $input = new CodedInputStream(hex2bin('808080'));
        $this->assertFalse($input->readVarint32($var));

        // Normal case.
        $input = new CodedInputStream(hex2bin('808001'));
        $this->assertTrue($input->readVarint32($var));
        $this->assertSame(16384, $var);
        $this->assertFalse($input->readVarint32($var));

        // Read two varint.
        $input = new CodedInputStream(hex2bin('808001808002'));
        $this->assertTrue($input->readVarint32($var));
        $this->assertSame(16384, $var);
        $this->assertTrue($input->readVarint32($var));
        $this->assertSame(32768, $var);
        $this->assertFalse($input->readVarint32($var));

        // Read a 64-bit integer. High-order bits should be discarded.
        $input = new CodedInputStream(hex2bin('808081808001'));
        $this->assertTrue($input->readVarint32($var));
        $this->assertSame(16384, $var);
        $this->assertFalse($input->readVarint32($var));
    }

    public function testReadTag()
    {
        $input = new CodedInputStream(hex2bin('808001'));
        $tag = $input->readTag();
        $this->assertSame(16384, $tag);
        $tag = $input->readTag();
        $this->assertSame(0, $tag);
    }

    public function testPushPopLimit()
    {
        $input = new CodedInputStream(hex2bin('808001'));
        $old_limit = $input->pushLimit(0);
        $tag = $input->readTag();
        $this->assertSame(0, $tag);
        $input->popLimit($old_limit);
        $tag = $input->readTag();
        $this->assertSame(16384, $tag);
    }

    public function testReadRaw()
    {
        $input = new CodedInputStream(hex2bin('808001'));
        $buffer = null;

        $this->assertTrue($input->readRaw(3, $buffer));
        $this->assertSame(hex2bin('808001'), $buffer);

        $this->assertFalse($input->readRaw(1, $buffer));
    }

    public function testWriteVarint32()
    {
        $output = new CodedOutputStream(3);
        $output->writeVarint32(16384, true);
        $this->assertSame(hex2bin('808001'), $output->getData());

        // Negative numbers are padded to be compatible with int64.
        $output = new CodedOutputStream(10);
        $output->writeVarint32(-43, false);
        $this->assertSame(hex2bin('D5FFFFFFFFFFFFFFFF01'), $output->getData());
    }

    public function testWriteVarint64()
    {
        $output = new CodedOutputStream(10);
        $output->writeVarint64(-43);
        $this->assertSame(hex2bin('D5FFFFFFFFFFFFFFFF01'), $output->getData());
    }

    public function testWriteLittleEndian32()
    {
        $output = new CodedOutputStream(4);
        $output->writeLittleEndian32(46);
        $this->assertSame(hex2bin('2E000000'), $output->getData());
    }

    public function testWriteLittleEndian64()
    {
        $output = new CodedOutputStream(8);
        $output->writeLittleEndian64(47);
        $this->assertSame(hex2bin('2F00000000000000'), $output->getData());
    }

    public function testWriteRaw()
    {
        $output = new CodedOutputStream(0);
        $this->assertTrue($output->writeRaw('ignored', 0));
        $this->assertSame('', $output->getData());

        $output = new CodedOutputStream(10);
        $this->assertTrue($output->writeRaw("a\x00b", 3));
        $this->assertTrue($output->writeRaw('ignored', 0));
        $this->assertTrue($output->writeRaw('cdef', 2));
        $this->assertSame("a\x00bcd\x00\x00\x00\x00\x00", $output->getData());
        $this->assertTrue($output->writeRaw('g', 3));

        $triggered = false;
        $triggeredErrno = null;
        $triggeredErrstr = null;
        set_error_handler(function ($errno, $errstr) use (&$triggered, &$triggeredErrno, &$triggeredErrstr) {
            $triggered = true;
            $triggeredErrno = $errno;
            $triggeredErrstr = $errstr;
            return true;
        });
        try {
            $this->assertFalse($output->writeRaw('xyz', 3));
        } finally {
            restore_error_handler();
        }
        $this->assertTrue($triggered);
        $this->assertSame(E_USER_NOTICE, $triggeredErrno);
        $this->assertSame("Output stream doesn't have enough buffer.", $triggeredErrstr);
        $this->assertSame("a\x00bcdg\x00\x00\x00\x00", $output->getData());

        $this->assertTrue($output->writeRaw('hi', 2));
        $this->assertSame("a\x00bcdg\x00\x00hi", $output->getData());
    }

    public function testWriteRawManyChunks()
    {
        $output = new CodedOutputStream(20000);
        for ($i = 0; $i < 10000; $i++) {
            if (!$output->writeRaw('ab', 2)) {
                $this->fail('writeRaw() failed at chunk ' . $i);
            }
        }
        $expected = str_repeat('ab', 10000);
        $this->assertSame($expected, $output->getData());
        $this->assertSame($expected, $output->getData());
    }

    public function testNestedAnyMergeFromJsonString()
    {
        // Ensure Any and BytesValue descriptors are registered in the pool.
        new Any();
        new BytesValue();

        $payload = str_repeat('x', 65536);
        $depth = 10;
        $json = '{"@type":"type.googleapis.com/google.protobuf.BytesValue","value":"' .
            base64_encode($payload) . '"}';
        for ($i = 0; $i < $depth; $i++) {
            $json = '{"@type":"type.googleapis.com/google.protobuf.Any","value":' .
                $json . '}';
        }

        $any = new Any();
        $any->mergeFromJsonString($json);

        $current = $any;
        for ($i = 0; $i < $depth; $i++) {
            $current = $current->unpack();
            $this->assertInstanceOf(Any::class, $current);
        }
        $unpacked = $current->unpack();
        $this->assertInstanceOf(BytesValue::class, $unpacked);
        $this->assertSame($payload, $unpacked->getValue());
    }

    public function testByteSize()
    {
        $m = new TestMessage();
        TestUtil::setTestMessage($m);
        $this->assertSame(504, $m->byteSize());
    }

    public function testPackedByteSize()
    {
        $m = new TestPackedMessage();
        TestUtil::setTestPackedMessage($m);
        $this->assertSame(166, $m->byteSize());
    }

    public function testArrayConstructorJsonCaseThrowsException()
    {
        $this->expectException(UnexpectedValueException::class);
        $this->expectExceptionMessage(
            'Invalid message property: optionalInt32');

        $m = new TestMessage([
            'optionalInt32' => -42,
        ]);
    }

    public function testArraysForMessagesThrowsException()
    {
        $this->expectException(TypeError::class);
        $this->expectExceptionMessage(
            'Argument #1 ($var) must be of type ?Foo\TestMessage\Sub, array given');

        $m = new TestMessage([
            'optional_message' => [
                'a' => 33
            ]
        ]);
    }

    public function testArrayConstructorWithNullValues()
    {
        $requestData = [
            'optional_message' => null,
        ];

        $m = new TestMessage($requestData);
        $this->assertSame(null, $m->getOptionalMessage());
    }

    /**
     * @dataProvider provideArrayConstructorWithNullValuesThrowsException
     */
    public function testArrayConstructorWithNullValuesThrowsException($fieldName)
    {
        $this->expectException(TypeError::class);
        $this->expectExceptionMessage('Argument #1 ($var) must be of type');

        $m = new TestMessage([$fieldName => null]);
    }

    public static function provideArrayConstructorWithNullValuesThrowsException()
    {
        return [
            ['optional_bool'],
            ['optional_string'],
            ['optional_bytes'],
            ['optional_int32'],
            ['optional_int64'],
            ['optional_uint32'],
            ['optional_uint64'],
            ['optional_sint32'],
            ['optional_sint64'],
            ['optional_fixed32'],
            ['optional_fixed64'],
            ['optional_sfixed32'],
            ['optional_sfixed64'],
            ['optional_float'],
            ['optional_double'],
            ['optional_enum'],
            ['repeated_int32'],
            ['map_int32_int32'],
        ];
    }

    private function assertJsonDepthBoundary(string $class, string $json, int $exactDepth): void
    {
        $ok = new $class();
        $ok->parseFromJsonStream(new RawInputStream($json), false, $exactDepth);
        $this->assertNotNull($ok);

        try {
            $fail = new $class();
            $fail->parseFromJsonStream(new RawInputStream($json), false, $exactDepth - 1);
            $this->fail("Expected GPBDecodeException for $class at limit " . ($exactDepth - 1));
        } catch (GPBDecodeException $e) {
            $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
        }
    }

    public function testJsonDecodeRecursionLimit()
    {
        new Int32Value();

        // Singular, repeated, and map message fields (including repeated leaf scalars).
        $this->assertJsonDepthBoundary(
            TestMessage::class,
            '{"recursive":{"recursive":{"optionalInt32":7}}}',
            3
        );
        $this->assertJsonDepthBoundary(
            TestMessage::class,
            '{"repeatedRecursive":[{"mapInt32Message":{"1":{"b":[42]}}}]}',
            3
        );

        // Nested Any with WKT payload, Value payload (binary depth 4 > JSON depth 3),
        // flattened message payload, and >100 raised payload.
        $this->assertJsonDepthBoundary(
            Any::class,
            '{"@type":"type.googleapis.com/google.protobuf.Any","value":' .
            '{"@type":"type.googleapis.com/google.protobuf.Int32Value","value":5}}',
            2
        );
        $this->assertJsonDepthBoundary(
            Any::class,
            '{"@type":"type.googleapis.com/google.protobuf.Value","value":{"a":{"b":1}}}',
            3
        );
        $this->assertJsonDepthBoundary(
            Any::class,
            '{"@type":"type.googleapis.com/foo.TestAny","any":' .
            '{"@type":"type.googleapis.com/google.protobuf.Int32Value","value":5}}',
            2
        );
        $deepJson = '{"optionalInt32":1}';
        for ($i = 0; $i < 119; $i++) {
            $deepJson = '{"recursive":' . $deepJson . '}';
        }
        $this->assertJsonDepthBoundary(
            Any::class,
            '{"@type":"type.googleapis.com/foo.TestMessage","recursive":' . $deepJson . '}',
            121
        );

        // Struct, ListValue, and Value containers (including JSON_ERROR_DEPTH at limit=1).
        $this->assertJsonDepthBoundary(Struct::class, '{"a":{"b":1}}', 2);
        $this->assertJsonDepthBoundary(ListValue::class, '[[[1]]]', 3);
        $this->assertJsonDepthBoundary(Value::class, '[[[[1]]]]', 4);
        foreach ([ListValue::class => '[[[1]]]', Value::class => '[[[[1]]]]'] as $cls => $json) {
            try {
                (new $cls())->parseFromJsonStream(new RawInputStream($json), false, 1);
                $this->fail("Expected GPBDecodeException for $cls when json_decode hits depth limit");
            } catch (GPBDecodeException $e) {
                $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
            }
        }

        // Weak-typed numeric string coerces to int; non-positive limits fail consistently on both entry points.
        (new Value())->parseFromJsonStream(new RawInputStream('1'), false, '1');
        $mergeMethod = new \ReflectionMethod(Message::class, 'mergeFromJsonArray');
        foreach ([0, -1] as $nonPositive) {
            try {
                (new Value())->parseFromJsonStream(new RawInputStream('1'), false, $nonPositive);
                $this->fail('Expected GPBDecodeException for non-positive parseFromJsonStream limit');
            } catch (GPBDecodeException $e) {
                $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
            }
            try {
                $mergeMethod->invoke(new Value(), 1, false, $nonPositive);
                $this->fail('Expected GPBDecodeException for non-positive mergeFromJsonArray limit');
            } catch (GPBDecodeException $e) {
                $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
            }
        }

        // Direct mergeFromJsonArray bounds cyclic PHP arrays without json_decode.
        $cycle = [];
        $cycle['recursive'] = &$cycle;
        try {
            $mergeMethod->invoke(new TestMessage(), $cycle, false, 5);
            $this->fail('Expected GPBDecodeException for cyclic array');
        } catch (GPBDecodeException $e) {
            $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
        }
    }

    public function testDefaultJsonDecodeRecursionLimit()
    {
        new Int32Value();
        $wrap = function (int $count, string $leaf, string $prefix, string $suffix): string {
            return str_repeat($prefix, $count) . $leaf . str_repeat($suffix, $count);
        };
        $makeNestedArray = function (int $wraps): array {
            $arr = ['optionalInt32' => 1];
            for ($i = 0; $i < $wraps; $i++) {
                $arr = ['recursive' => $arr];
            }
            return $arr;
        };

        $anyLeaf = '{"@type":"type.googleapis.com/google.protobuf.Int32Value","value":5}';
        $anyWrap = '{"@type":"type.googleapis.com/google.protobuf.Any","value":';
        $mergeMethod = new \ReflectionMethod(Message::class, 'mergeFromJsonArray');
        $cases = [
            'message' => [
                function () use ($wrap) {
                    (new TestMessage())->mergeFromJsonString(
                        $wrap(99, '{"optionalInt32":1}', '{"recursive":', '}')
                    );
                },
                function () use ($wrap) {
                    (new TestMessage())->mergeFromJsonString(
                        $wrap(100, '{"optionalInt32":1}', '{"recursive":', '}')
                    );
                },
            ],
            'any' => [
                function () use ($wrap, $anyLeaf, $anyWrap) {
                    (new Any())->mergeFromJsonString($wrap(99, $anyLeaf, $anyWrap, '}'));
                },
                function () use ($wrap, $anyLeaf, $anyWrap) {
                    (new Any())->mergeFromJsonString($wrap(100, $anyLeaf, $anyWrap, '}'));
                },
            ],
            'struct' => [
                function () use ($wrap) {
                    (new Struct())->mergeFromJsonString($wrap(99, '{"b":1}', '{"a":', '}'));
                },
                function () use ($wrap) {
                    (new Struct())->mergeFromJsonString($wrap(100, '{"b":1}', '{"a":', '}'));
                },
            ],
            'list_value' => [
                function () use ($wrap) {
                    (new ListValue())->mergeFromJsonString($wrap(100, '1', '[', ']'));
                },
                function () use ($wrap) {
                    (new ListValue())->mergeFromJsonString($wrap(101, '1', '[', ']'));
                },
            ],
            'value' => [
                function () use ($wrap) {
                    (new Value())->mergeFromJsonString($wrap(99, '{"b":1}', '{"a":', '}'));
                },
                function () use ($wrap) {
                    (new Value())->mergeFromJsonString($wrap(100, '{"b":1}', '{"a":', '}'));
                },
            ],
            'mergeFromJsonArray' => [
                function () use ($mergeMethod, $makeNestedArray) {
                    $mergeMethod->invoke(new TestMessage(), $makeNestedArray(99), false);
                },
                function () use ($mergeMethod, $makeNestedArray) {
                    $mergeMethod->invoke(new TestMessage(), $makeNestedArray(100), false);
                },
            ],
        ];

        foreach ($cases as $name => [$okCall, $tooDeepCall]) {
            $okCall();
            $threw = false;
            try {
                $tooDeepCall();
            } catch (GPBDecodeException $e) {
                $threw = true;
                $this->assertSame('Error occurred during parsing: Max nesting exceeded', $e->getMessage());
            }
            $this->assertTrue($threw, "Expected default JSON recursion limit failure for $name");
        }
    }

    public function testSerializeToStringCycleAndMapRecursionLimit()
    {
        $cycle = new TestMessage();
        $cycle->setRecursive($cycle);
        $threwCycle = false;
        try {
            $cycle->serializeToString(5);
        } catch (\Exception $e) {
            $threwCycle = true;
            $this->assertStringContainsString('Max nesting exceeded', $e->getMessage());
        }
        $this->assertTrue($threwCycle, 'Expected Exception for cyclic message serialization');

        $root = new TestMessage();
        $child = new TestMessage();
        $grandchild = new TestMessage();
        $grandchild->setOptionalInt32(9);
        $child->getMapRecursive()[1] = $grandchild;
        $root->getMapRecursive()[1] = $child;

        $this->assertNotEmpty($root->serializeToString(2));
        $this->assertNotEmpty($root->serializeToString('2'));
        foreach ([$grandchild, $root] as $msg) {
            foreach ([0, -1, null] as $nonPositive) {
                $threwNonPositive = false;
                try {
                    $msg->serializeToString($nonPositive);
                } catch (\Exception $e) {
                    $threwNonPositive = true;
                    $this->assertStringContainsString('Max nesting exceeded', $e->getMessage());
                }
                $this->assertTrue($threwNonPositive, 'Expected Exception for non-positive recursion limit');
            }
        }
        $threwMap = false;
        try {
            $root->serializeToString(1);
        } catch (\Exception $e) {
            $threwMap = true;
            $this->assertStringContainsString('Max nesting exceeded', $e->getMessage());
        }
        $this->assertTrue($threwMap, 'Expected Exception for map message exceeding recursion limit');

        $repChild = new TestMessage();
        $repChild->setRepeatedRecursive([$grandchild]);
        $repRoot = new TestMessage();
        $repRoot->setRepeatedRecursive([$repChild]);

        $this->assertNotEmpty($repRoot->serializeToString(2));
        $threwRepeated = false;
        try {
            $repRoot->serializeToString(1);
        } catch (\Exception $e) {
            $threwRepeated = true;
            $this->assertStringContainsString('Max nesting exceeded', $e->getMessage());
        }
        $this->assertTrue($threwRepeated, 'Expected Exception for repeated message exceeding recursion limit');
    }
}
