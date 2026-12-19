<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerToggleSprintEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $isSprinting;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->isSprinting = $args[1] ?? null;
    }
    public function getIsSprinting() { return $this->isSprinting; }
    public function setIsSprinting($value) { $this->isSprinting = $value; }
}
