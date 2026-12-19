<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerAnimationEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $animationType;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->animationType = $args[1] ?? null;
    }
    public function getAnimationType() { return $this->animationType; }
    public function setAnimationType($value) { $this->animationType = $value; }
}
