<?php
namespace pocketmine\event\player;


/* Fired by Emberstone (only sent by the server while a plugin listens). */
class PlayerRespawnEvent extends PlayerEvent {
    public static $handlerList = null;
    protected $respawnPosition;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->respawnPosition = $args[1] ?? null;
    }
    public function getRespawnPosition() { return $this->respawnPosition; }
    public function setRespawnPosition($value) { $this->respawnPosition = $value; }
}
