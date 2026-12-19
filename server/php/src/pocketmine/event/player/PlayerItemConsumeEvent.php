<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerItemConsumeEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $item;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->item = $args[1] ?? null;
    }
    public function getItem() { return $this->item; }
    public function setItem($value) { $this->item = $value; }
}
