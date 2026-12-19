<?php
namespace pocketmine\event\server;

use pocketmine\event\Cancellable;

/* Fired by Emberstone (only sent by the server while a plugin listens). */
class DataPacketReceiveEvent extends ServerEvent implements Cancellable {
    public static $handlerList = null;
    protected $player;
    protected $packet;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->packet = $args[1] ?? null;
    }
    public function getPlayer() { return $this->player; }
    public function setPlayer($value) { $this->player = $value; }
    public function getPacket() { return $this->packet; }
    public function setPacket($value) { $this->packet = $value; }
}
