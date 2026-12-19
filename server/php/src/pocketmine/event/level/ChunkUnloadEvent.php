<?php
namespace pocketmine\event\level;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class ChunkUnloadEvent extends LevelEvent implements Cancellable {
    public static $handlerList = null;
}
