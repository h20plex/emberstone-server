<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Fired when someone logs in, before the game makes their player (cancel = refused with the kick message). */
class PlayerPreLoginEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $kickMessage;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->kickMessage = $args[1] ?? null;
    }
    public function getKickMessage() { return $this->kickMessage; }
    public function setKickMessage($value) { $this->kickMessage = $value; }
}
