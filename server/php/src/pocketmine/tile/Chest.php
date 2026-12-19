<?php
namespace pocketmine\tile;

use emberstone\Bridge;
use pocketmine\inventory\ChestInventory;
use pocketmine\inventory\InventoryHolder;
use pocketmine\item\Item;

/*
 * A chest: its items are the game's own, read and written in the chest's
 * world. getInventory() is the whole chest (54 slots for a double chest),
 * getRealInventory() this chest alone, as PocketMine.
 */
class Chest extends Spawnable implements InventoryHolder {
    /* PocketMine's NBT: Items = [{Slot, id, Damage, Count}...] */
    protected function ncFromNBT($nbt) {
        if (!isset($nbt->Items) || !is_object($nbt->Items)) return;
        foreach ($nbt->Items as $it) {
            if (!is_object($it) || !isset($it['Slot'])) continue;
            $this->setItem((int) $it['Slot'], Item::get((int) ($it['id'] ?? 0), (int) ($it['Damage'] ?? 0), (int) ($it['Count'] ?? 1)));
        }
    }
    private $inventory, $real;

    public function getInventory() {
        if (!$this->inventory) $this->inventory = new ChestInventory($this, false);
        return $this->inventory;
    }
    public function getRealInventory() {
        if (!$this->real) $this->real = new ChestInventory($this, true);
        return $this->real;
    }

    /* the chest alone, as PocketMine's Chest tile */
    public function getSize() { return 27; }
    public function getItem($index) { return $this->getRealInventory()->getItem($index); }
    public function setItem($index, Item $item) { return $this->getRealInventory()->setItem($index, $item); }
    public function getName() { return "Chest"; }
    public function hasName() { return false; }
    public function setName($name) {}   /* 0.11 chests have no names */

    public function isPaired() { return $this->getInventory()->getSize() > 27; }
    public function getPair() {
        if (!$this->isPaired()) return null;
        foreach ([[1, 0], [-1, 0], [0, 1], [0, -1]] as [$dx, $dz])
            if ($this->level->getBlockIdAt($this->x + $dx, $this->y, $this->z + $dz) === 54)
                return new Chest($this->x + $dx, $this->y, $this->z + $dz, $this->level);
        return null;
    }
    /* the game pairs chests itself when they're placed side by side */
    public function pairWith($tile) { return false; }
    public function unpair() { return false; }
}
