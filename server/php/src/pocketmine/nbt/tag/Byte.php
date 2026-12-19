<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class Byte extends NamedTag {
    protected $value = 0;
    public function getType() { return NBT::TAG_Byte; }
    public function read(NBT $nbt) { $this->value = $nbt->getByte(); }
    public function write(NBT $nbt) { $nbt->putByte((int) $this->value); }
}
