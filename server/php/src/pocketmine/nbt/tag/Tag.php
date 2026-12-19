<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

/* One value in an NBT tree (Minecraft's data format for entities, chests, signs...). */
abstract class Tag extends \stdClass {
    protected $value;
    public function getValue() { return $this->value; }
    public function setValue($value) { $this->value = $value; }
    abstract public function getType();
    abstract public function write(NBT $nbt);
    abstract public function read(NBT $nbt);
    public function __toString() { return (string) (is_scalar($this->value) ? $this->value : ''); }
}
