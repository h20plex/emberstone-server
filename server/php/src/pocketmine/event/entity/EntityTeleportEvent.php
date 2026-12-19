<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityTeleportEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $from;
    protected $to;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->from = $args[1] ?? null;
        $this->to = $args[2] ?? null;
    }
    public function getFrom() { return $this->from; }
    public function setFrom($value) { $this->from = $value; }
    public function getTo() { return $this->to; }
    public function setTo($value) { $this->to = $value; }
}
