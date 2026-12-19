<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityShootBowEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $bow;
    protected $projectile;
    protected $force;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->bow = $args[1] ?? null;
        $this->projectile = $args[2] ?? null;
        $this->force = $args[3] ?? null;
    }
    public function getBow() { return $this->bow; }
    public function setBow($value) { $this->bow = $value; }
    public function getProjectile() { return $this->projectile; }
    public function setProjectile($value) { $this->projectile = $value; }
    public function getForce() { return $this->force; }
    public function setForce($value) { $this->force = $value; }
}
