--TEST--
GH-32302: messages still alive at request shutdown must not crash the process
--FILE--
<?php
class Hold {
    public static $messages = [];
}

for ($i = 0; $i < 32768; $i++) {
    Hold::$messages[] = new Google\Protobuf\FieldMask();
}

echo "ok\n";
?>
--EXPECT--
ok
