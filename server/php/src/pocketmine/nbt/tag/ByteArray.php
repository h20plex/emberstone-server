<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class ByteArray extends NamedTag {
    protected $value = "";
    public function getType() { return NBT::TAG_ByteArray; }
    public function read(NBT $nbt) { $this->value = $nbt->get($nbt->getInt()); }
    public function write(NBT $nbt) { $nbt->putInt(strlen((string) $this->value)); $nbt->put((string) $this->value); }
}
