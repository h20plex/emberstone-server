<?php
namespace pocketmine\event\level;


/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class ChunkLoadEvent extends LevelEvent {
    public static $handlerList = null;
}
