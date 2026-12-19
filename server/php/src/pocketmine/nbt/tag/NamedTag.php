<?php
namespace pocketmine\nbt\tag;

abstract class NamedTag extends Tag {
    protected $__name;
    /** @param string|false $name */
    public function __construct($name = "", $value = null) {
        $this->__name = ($name === null || $name === false) ? "" : (string) $name;
        if ($value !== null) $this->value = $value;
    }
    public function getName() { return $this->__name; }
    public function setName($name) { $this->__name = (string) $name; }
}
