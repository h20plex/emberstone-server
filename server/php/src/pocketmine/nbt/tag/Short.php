<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class Short extends NamedTag {
    protected $value = 0;
    public function getType() { return NBT::TAG_Short; }
    public function read(NBT $nbt) { $this->value = $nbt->getShort(); }
    public function write(NBT $nbt) { $nbt->putShort((int) $this->value); }
}
