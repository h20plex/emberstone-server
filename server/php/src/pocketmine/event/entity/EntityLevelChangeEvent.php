<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Fired when a plugin teleports a player into another world (cancel = they stay). */
class EntityLevelChangeEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    protected $originLevel;
    protected $targetLevel;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->originLevel = $args[1] ?? null;
        $this->targetLevel = $args[2] ?? null;
    }
    public function getOriginLevel() { return $this->originLevel; }
    public function setOriginLevel($value) { $this->originLevel = $value; }
    public function getTargetLevel() { return $this->targetLevel; }
    public function setTargetLevel($value) { $this->targetLevel = $value; }
    /* PocketMine's names */
    public function getOrigin() { return $this->originLevel; }
    public function getTarget() { return $this->targetLevel; }
}
