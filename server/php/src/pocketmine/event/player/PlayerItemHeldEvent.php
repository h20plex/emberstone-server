<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* A player picks another item to hold (switches hotbar slot). Cancel = they keep holding the old one. */
class PlayerItemHeldEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $item;
    protected $slot;
    protected $inventorySlot;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->item = $args[1] ?? null;
        $this->inventorySlot = $args[2] ?? null;   /* (player, item, inventory slot, hotbar slot), as PocketMine */
        $this->slot = $args[3] ?? null;
    }
    public function getItem() { return $this->item; }
    public function setItem($value) { $this->item = $value; }
    public function getSlot() { return $this->slot; }
    public function setSlot($value) { $this->slot = $value; }
    public function getInventorySlot() { return $this->inventorySlot; }
    public function setInventorySlot($value) { $this->inventorySlot = $value; }
}
