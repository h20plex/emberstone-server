<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

class Double extends NamedTag {
    protected $value = 0.0;
    public function getType() { return NBT::TAG_Double; }
    public function read(NBT $nbt) { $this->value = $nbt->getDouble(); }
    public function write(NBT $nbt) { $nbt->putDouble((float) $this->value); }
}
