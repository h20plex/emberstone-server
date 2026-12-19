<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class ExplosionPrimeEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $force;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->force = $args[1] ?? null;
    }
    public function getForce() { return $this->force; }
    public function setForce($value) { $this->force = $value; }
}
