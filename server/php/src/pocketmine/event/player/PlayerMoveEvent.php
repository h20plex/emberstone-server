<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Fired by Emberstone (only sent by the server while a plugin listens). */
class PlayerMoveEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $from;
    protected $to;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->from = $args[1] ?? null;
        $this->to = $args[2] ?? null;
    }
    public function getFrom() { return $this->from; }
    public function setFrom($value) { $this->from = $value; }
    public function getTo() { return $this->to; }
    public function setTo($value) { $this->to = $value; }
}
