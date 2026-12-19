<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

/* A list of tags of one type (PocketMine 1.5 called NBT lists "Enum"). */
class Enum extends NamedTag implements \ArrayAccess, \Countable, \IteratorAggregate {
    private $tagType = NBT::TAG_End;
    public function __construct($name = "", $value = []) {
        $this->__name = ($name === null || $name === false) ? "" : (string) $name;
        foreach ((array) $value as $k => $v) $this->$k = $v;
    }
    public function getType() { return NBT::TAG_Enum; }
    public function setTagType($type) { $this->tagType = (int) $type; }
    public function getTagType() { return $this->tagType; }
    private function kids() { $o = []; foreach (get_object_vars($this) as $k => $v) if ($v instanceof Tag) $o[$k] = $v; return $o; }
    public function getValue() { return $this->kids(); }
    public function setValue($value) { foreach ($this->kids() as $k => $v) unset($this->$k); foreach ((array) $value as $k => $v) $this->$k = $v; }
    public function getCount() { return count($this->kids()); }
    public function count(): int { return $this->getCount(); }
    public function getIterator(): \Iterator { return new \ArrayIterator($this->kids()); }
    public function offsetExists($o): bool { return isset($this->$o) && $this->$o instanceof Tag; }
    #[\ReturnTypeWillChange]
    public function offsetGet($o) {
        if (!isset($this->$o) || !($this->$o instanceof Tag)) return null;
        return ($this->$o instanceof Compound || $this->$o instanceof Enum) ? $this->$o : $this->$o->getValue();
    }
    public function offsetSet($o, $v): void {
        if ($v instanceof Tag) { if ($o === null) $o = count($this->kids()); $this->$o = $v; }
        elseif (isset($this->$o) && $this->$o instanceof Tag) $this->$o->setValue($v);
    }
    public function offsetUnset($o): void { unset($this->$o); }
    public function read(NBT $nbt) {
        foreach ($this->kids() as $k => $v) unset($this->$k);
        $this->tagType = $nbt->getByte();
        $n = $nbt->getInt();
        for ($i = 0; $i < $n && !$nbt->feof(); ++$i) {
            $tag = NBT::createTag($this->tagType);
            if ($tag === null) break;
            $tag->read($nbt);
            $this->{$i} = $tag;
        }
    }
    public function write(NBT $nbt) {
        $kids = array_values($this->kids());
        $type = $this->tagType;
        if ($type === NBT::TAG_End && $kids) $type = $kids[0]->getType();
        $nbt->putByte($type);
        $nbt->putInt(count($kids));
        foreach ($kids as $tag) $tag->write($nbt);
    }
}
