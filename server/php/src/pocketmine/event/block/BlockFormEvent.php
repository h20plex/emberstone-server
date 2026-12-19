<?php
namespace pocketmine\event\block;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class BlockFormEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    protected $newState;
    public function __construct(...$args) {
        $this->block = $args[0] ?? null;
        $this->newState = $args[1] ?? null;
    }
    public function getNewState() { return $this->newState; }
    public function setNewState($value) { $this->newState = $value; }
}
