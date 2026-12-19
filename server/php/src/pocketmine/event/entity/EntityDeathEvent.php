<?php
namespace pocketmine\event\entity;


/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityDeathEvent extends EntityEvent {
    public static $handlerList = null;
    protected $drops;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->drops = $args[1] ?? null;
    }
    public function getDrops() { return $this->drops; }
    public function setDrops($value) { $this->drops = $value; }
}
