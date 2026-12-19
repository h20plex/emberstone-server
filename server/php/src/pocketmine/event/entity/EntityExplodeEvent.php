<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class EntityExplodeEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $position;
    protected $blocks;
    protected $yield;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->position = $args[1] ?? null;
        $this->blocks = $args[2] ?? null;
        $this->yield = $args[3] ?? null;
    }
    public function getPosition() { return $this->position; }
    public function setPosition($value) { $this->position = $value; }
    public function getBlocks() { return $this->blocks; }
    public function setBlocks($value) { $this->blocks = $value; }
    public function getYield() { return $this->yield; }
    public function setYield($value) { $this->yield = $value; }
}
