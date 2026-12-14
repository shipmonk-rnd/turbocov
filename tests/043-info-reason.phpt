--TEST--
The information of the extension tells why it cannot collect coverage
--EXTENSIONS--
turbocov
--INI--
turbocov.enabled=0
--FILE--
<?php
(new ReflectionExtension('turbocov'))->info();
?>
--EXPECTF--
turbocov

turbocov support => disabled
turbocov version => %s
Registered as => turbocov
Cannot collect coverage => turbocov.enabled is 0
%a
