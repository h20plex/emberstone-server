<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class StringTag extends NamedTag {
    protected $value = "";
    public function getType() { return NBT::TAG_String; }
    public function read(NBT $nbt) { $this->value = $nbt->getString(); }
    public function write(NBT $nbt) { $nbt->putString((string) $this->value); }
}
