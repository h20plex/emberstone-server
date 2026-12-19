<?php
namespace pocketmine\event\player;


/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerBedLeaveEvent extends PlayerEvent {
    public static $handlerList = null;
    protected $bed;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->bed = $args[1] ?? null;
    }
    public function getBed() { return $this->bed; }
    public function setBed($value) { $this->bed = $value; }
}
