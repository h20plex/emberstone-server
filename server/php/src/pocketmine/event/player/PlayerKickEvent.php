<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerKickEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $reason;
    protected $quitMessage;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->reason = $args[1] ?? null;
        $this->quitMessage = $args[2] ?? null;
    }
    public function getReason() { return $this->reason; }
    public function setReason($value) { $this->reason = $value; }
    public function getQuitMessage() { return $this->quitMessage; }
    public function setQuitMessage($value) { $this->quitMessage = $value; }
}
