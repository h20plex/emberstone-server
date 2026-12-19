<?php
namespace pocketmine\event\entity;


/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class ProjectileHitEvent extends EntityEvent {
    public static $handlerList = null;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
    }
}
