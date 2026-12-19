<?php
namespace emberstone;

/* Methods PocketMine has that Emberstone doesn't yet: a warning once, not a crash. */
trait Unsupported {
    public function __call($name, $args) {
        Bridge::unsupported((new \ReflectionClass($this))->getShortName() . '::' . $name . '()');
        return null;
    }

    public static function __callStatic($name, $args) {
        Bridge::unsupported(static::class . '::' . $name . '()');
        return null;
    }
}
