<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class Long extends NamedTag {
    protected $value = 0;
    public function getType() { return NBT::TAG_Long; }
    public function read(NBT $nbt) { $this->value = $nbt->getLong(); }
    public function write(NBT $nbt) { $nbt->putLong((int) $this->value); }
}
