<?php
namespace pocketmine\inventory;

use emberstone\Bridge;
use pocketmine\item\Item;

/*
 * A chest's slots (27, or 54 for a double chest), read live from the game.
 * Changes are made in the chest's world at once (or as soon as its chunk is
 * there); whoever has the chest open sees them.
 */
class ChestInventory extends ContainerInventory {
    use \emberstone\Unsupported;

    private $holder, $half;

    public function __construct($holder, $half = false) { $this->holder = $holder; $this->half = $half ? 1 : 0; }

    public function getHolder() { return $this->holder; }
    public function getName() { return "Chest"; }
    public function getTitle() { return "Chest"; }
    public function getMaxStackSize() { return 64; }
    public function setMaxStackSize($size) {}
    public function getType() { return null; }
    public function getViewers() { return []; }
    public function open($who) { return false; }
    public function close($who) {}
    public function onOpen($who) {}
    public function onClose($who) {}
    public function sendContents($target) {}
    public function sendSlot($index, $target) {}

    /** [size, "id:count:aux"...], or [-1] when the chest is gone */
    private function read() {
        $h = $this->holder;
        return Bridge::ask('chest', $h->ncWorld(), $h->x, $h->y, $h->z, $this->half);
    }
    private static function item($s) {
        [$id, $count, $aux] = array_map('intval', explode(':', $s) + [0, 0, 0]);
        return $id > 0 ? Item::get($id, $aux, $count) : Item::get(Item::AIR, 0, 0);
    }

    public function getSize() { $n = (int) ($this->read()[0] ?? -1); return $n > 0 ? $n : 27; }

    public function getItem($index) {
        $r = $this->read();
        return self::item($r[1 + (int) $index] ?? '0:0:0');
    }

    public function setItem($index, Item $item, $send = true) {
        $index = (int) $index;
        if ($index < 0 || $index >= ($this->half ? 27 : 54)) return false;
        $h = $this->holder;
        $id = $item->getId();
        Bridge::act('chestslot', $h->ncWorld(), $h->x, $h->y, $h->z, $this->half, $index,
            $id, $id ? max(0, $item->getCount()) : 0, (int) $item->getDamage());
        return true;
    }

    /** slot => Item, empty slots left out (as PocketMine) */
    public function getContents() {
        $r = $this->read();
        $out = [];
        for ($i = 1; $i < count($r); $i++) {
            $item = self::item($r[$i]);
            if ($item->getId() !== 0) $out[$i - 1] = $item;
        }
        return $out;
    }
    public function setContents(array $items, $send = true) {
        $n = $this->getSize();
        for ($i = 0; $i < $n; $i++) $this->setItem($i, $items[$i] ?? Item::get(Item::AIR, 0, 0));
    }
    public function clear($index, $send = true) { return $this->setItem($index, Item::get(Item::AIR, 0, 0)); }
    public function clearAll() { $n = $this->getSize(); for ($i = 0; $i < $n; $i++) $this->clear($i); }

    private static function same(Item $a, Item $b) { return $a->getId() === $b->getId() && $a->getDamage() === $b->getDamage(); }

    public function contains(Item $item) {
        $need = max(1, $item->getCount());
        foreach ($this->getContents() as $i) if (self::same($i, $item)) $need -= $i->getCount();
        return $need <= 0;
    }
    public function all(Item $item) { return array_filter($this->getContents(), fn($i) => self::same($i, $item)); }
    public function first(Item $item) {
        foreach ($this->getContents() as $slot => $i) if (self::same($i, $item) && $i->getCount() >= $item->getCount()) return $slot;
        return -1;
    }
    public function firstEmpty() {
        $have = $this->getContents();
        $n = $this->getSize();
        for ($i = 0; $i < $n; $i++) if (!isset($have[$i])) return $i;
        return -1;
    }
    public function canAddItem(Item $item) {
        $left = $item->getCount();
        $have = $this->getContents();
        $n = $this->getSize();
        for ($i = 0; $i < $n && $left > 0; $i++) {
            if (!isset($have[$i])) $left -= $item->getMaxStackSize();
            elseif (self::same($have[$i], $item)) $left -= max(0, $item->getMaxStackSize() - $have[$i]->getCount());
        }
        return $left <= 0;
    }
    /** puts the items in (stacking first, like PocketMine); returns what didn't fit */
    public function addItem(...$slots) {
        $have = $this->getContents();
        $n = $this->getSize();
        $left = [];
        foreach ($slots as $item) {
            if (!$item instanceof Item || $item->getId() === 0 || $item->getCount() <= 0) continue;
            $count = $item->getCount();
            $max = max(1, $item->getMaxStackSize());
            for ($i = 0; $i < $n && $count > 0; $i++) {   /* onto stacks of the same */
                if (!isset($have[$i]) || !self::same($have[$i], $item) || $have[$i]->getCount() >= $max) continue;
                $put = min($count, $max - $have[$i]->getCount());
                $have[$i]->setCount($have[$i]->getCount() + $put);
                $this->setItem($i, $have[$i]);
                $count -= $put;
            }
            for ($i = 0; $i < $n && $count > 0; $i++) {   /* then empty slots */
                if (isset($have[$i])) continue;
                $put = min($count, $max);
                $have[$i] = Item::get($item->getId(), $item->getDamage(), $put);
                $this->setItem($i, $have[$i]);
                $count -= $put;
            }
            if ($count > 0) { $l = clone $item; $l->setCount($count); $left[] = $l; }
        }
        return $left;
    }
    public function remove(Item $item) { foreach (array_keys($this->all($item)) as $slot) $this->clear($slot); }
    public function removeItem(...$slots) {
        $left = [];
        foreach ($slots as $item) {
            $n = $item->getCount();
            foreach ($this->getContents() as $slot => $i) {
                if ($n <= 0) break;
                if (!self::same($i, $item)) continue;
                $take = min($n, $i->getCount());
                $i->setCount($i->getCount() - $take);
                $this->setItem($slot, $i->getCount() > 0 ? $i : Item::get(Item::AIR, 0, 0));
                $n -= $take;
            }
            if ($n > 0) { $l = clone $item; $l->setCount($n); $left[] = $l; }
        }
        return $left;
    }
}
