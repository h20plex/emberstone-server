<?php
namespace pocketmine\nbt\tag;

use pocketmine\nbt\NBT;

/* Named children, reachable as $tag->Name, $tag["Name"] or by looping. */
class Compound extends NamedTag implements \ArrayAccess, \Countable, \IteratorAggregate {
    public function __construct($name = "", $value = []) {
        $this->__name = ($name === null || $name === false) ? "" : (string) $name;
        /* a list of tags goes under each tag's own name, as PocketMine's */
        foreach ((array) $value as $k => $v) $this->{(is_int($k) && $v instanceof NamedTag && $v->getName() !== '') ? $v->getName() : $k} = $v;
    }
    public function getType() { return NBT::TAG_Compound; }
    private function kids() { $o = []; foreach (get_object_vars($this) as $k => $v) if ($v instanceof Tag) $o[$k] = $v; return $o; }
    public function getValue() { return $this->kids(); }
    public function setValue($value) {
        foreach ($this->kids() as $k => $v) unset($this->$k);
        foreach ((array) $value as $k => $v) $this->{(is_int($k) && $v instanceof NamedTag && $v->getName() !== '') ? $v->getName() : $k} = $v;
    }
    public function getCount() { return count($this->kids()); }
    public function count(): int { return $this->getCount(); }
    public function getIterator(): \Iterator { return new \ArrayIterator($this->kids()); }
    public function offsetExists($o): bool { return isset($this->$o) && $this->$o instanceof Tag; }
    #[\ReturnTypeWillChange]
    public function offsetGet($o) { return (isset($this->$o) && $this->$o instanceof Tag) ? $this->$o->getValue() : null; }
    public function offsetSet($o, $v): void {
        if ($v instanceof Tag) $this->$o = $v;
        elseif (isset($this->$o) && $this->$o instanceof Tag) $this->$o->setValue($v);
    }
    public function offsetUnset($o): void { unset($this->$o); }
    public function read(NBT $nbt) {
        foreach ($this->kids() as $k => $v) unset($this->$k);
        while (!$nbt->feof()) {
            $tag = $nbt->readTag();
            if ($tag instanceof End) break;
            if ($tag instanceof NamedTag && $tag->getName() !== "") $this->{$tag->getName()} = $tag;
            elseif ($tag instanceof NamedTag) $this->{count($this->kids())} = $tag;
        }
    }
    public function write(NBT $nbt) {
        foreach ($this->kids() as $tag) if (!($tag instanceof End)) $nbt->writeTag($tag);
        $nbt->writeTag(new End);
    }
    public function __toString() { return "Compound[" . $this->getName() . "]"; }
}
