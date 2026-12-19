<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class FloatTag extends NamedTag {
    protected $value = 0.0;
    public function getType() { return NBT::TAG_Float; }
    public function read(NBT $nbt) { $this->value = $nbt->getFloat(); }
    public function write(NBT $nbt) { $nbt->putFloat((float) $this->value); }
}
