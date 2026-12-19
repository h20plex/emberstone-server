<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerToggleSneakEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $isSneaking;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->isSneaking = $args[1] ?? null;
    }
    public function getIsSneaking() { return $this->isSneaking; }
    public function setIsSneaking($value) { $this->isSneaking = $value; }
}
