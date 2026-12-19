<?php
namespace pocketmine\event\server;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class RemoteServerCommandEvent extends ServerCommandEvent {
    public static $handlerList = null;
}
