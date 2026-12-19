<?php
namespace pocketmine\event\block;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class LeavesDecayEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    public function __construct(...$args) {
        $this->block = $args[0] ?? null;
    }
}
