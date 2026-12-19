<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class IntArray extends NamedTag {
    protected $value = [];
    public function getType() { return NBT::TAG_IntArray; }
    public function read(NBT $nbt) { $this->value = []; $n = $nbt->getInt(); for ($i = 0; $i < $n; ++$i) $this->value[] = $nbt->getInt(); }
    public function write(NBT $nbt) { $nbt->putInt(count($this->value)); foreach ($this->value as $v) $nbt->putInt((int) $v); }
}
