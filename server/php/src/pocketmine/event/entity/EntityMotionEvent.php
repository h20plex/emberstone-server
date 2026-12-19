<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityMotionEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $motion;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->motion = $args[1] ?? null;
    }
    public function getMotion() { return $this->motion; }
    public function setMotion($value) { $this->motion = $value; }
}
