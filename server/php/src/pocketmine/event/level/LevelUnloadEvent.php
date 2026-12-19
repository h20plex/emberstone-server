<?php
namespace pocketmine\event\level;

use pocketmine\event\Cancellable;

/* A world is about to be unloaded (Server::unloadLevel); cancelling keeps it. */
class LevelUnloadEvent extends LevelEvent implements Cancellable {
    public static $handlerList = null;
}
