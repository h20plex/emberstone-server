<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityCombustEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $duration;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->duration = $args[1] ?? null;
    }
    public function getDuration() { return $this->duration; }
    public function setDuration($value) { $this->duration = $value; }
}
