<?php
namespace pocketmine\event\block;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class BlockSpreadEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    protected $source;
    protected $newState;
    public function __construct(...$args) {
        $this->block = $args[0] ?? null;
        $this->source = $args[1] ?? null;
        $this->newState = $args[2] ?? null;
    }
    public function getSource() { return $this->source; }
    public function setSource($value) { $this->source = $value; }
    public function getNewState() { return $this->newState; }
    public function setNewState($value) { $this->newState = $value; }
}
