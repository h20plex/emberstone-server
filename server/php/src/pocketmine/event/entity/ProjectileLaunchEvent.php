<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class ProjectileLaunchEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
    }
}
