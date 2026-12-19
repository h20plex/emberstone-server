<?php
namespace pocketmine\inventory\transaction;

use pocketmine\item\Item;

/* One change in a transaction: sourceItem goes, targetItem takes its place. */
class NcAction {
    private $inventory, $slot, $source, $target;

    public function __construct($inventory, $slot, Item $source, Item $target) {
        $this->inventory = $inventory; $this->slot = $slot; $this->source = $source; $this->target = $target;
    }
    public function getInventory() { return $this->inventory; }
    public function getSlot() { return $this->slot; }
    public function getSourceItem() { return clone $this->source; }
    public function getTargetItem() { return clone $this->target; }
}
