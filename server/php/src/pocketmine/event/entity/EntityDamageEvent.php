<?php
namespace pocketmine\event\entity;

use pocketmine\entity\Entity;
use pocketmine\event\Cancellable;

class EntityDamageEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;

    const MODIFIER_BASE = 0;
    const MODIFIER_ARMOR = 1;
    const MODIFIER_STRENGTH = 2;
    const MODIFIER_WEAKNESS = 3;
    const MODIFIER_RESISTANCE = 4;

    const CAUSE_CONTACT = 0;
    const CAUSE_ENTITY_ATTACK = 1;
    const CAUSE_PROJECTILE = 2;
    const CAUSE_SUFFOCATION = 3;
    const CAUSE_FALL = 4;
    const CAUSE_FIRE = 5;
    const CAUSE_FIRE_TICK = 6;
    const CAUSE_LAVA = 7;
    const CAUSE_DROWNING = 8;
    const CAUSE_BLOCK_EXPLOSION = 9;
    const CAUSE_ENTITY_EXPLOSION = 10;
    const CAUSE_VOID = 11;
    const CAUSE_SUICIDE = 12;
    const CAUSE_MAGIC = 13;
    const CAUSE_CUSTOM = 14;

    private $cause;
    private $modifiers;
    private $originals;

    public function __construct(Entity $entity, $cause, $damage) {
        $this->entity = $entity;
        $this->cause = $cause;
        $this->modifiers = is_array($damage) ? $damage : [self::MODIFIER_BASE => $damage];
        $this->originals = $this->modifiers;
    }

    public function getCause() { return $this->cause; }
    public function getOriginalDamage($type = self::MODIFIER_BASE) { return $this->originals[$type] ?? 0; }
    public function getDamage($type = self::MODIFIER_BASE) { return $this->modifiers[$type] ?? 0; }
    public function setDamage($damage, $type = self::MODIFIER_BASE) { $this->modifiers[$type] = $damage; }
    public function isApplicable($type) { return isset($this->modifiers[$type]); }
    public function getFinalDamage() { return array_sum($this->modifiers); }
    public function ncChanged() { return $this->modifiers != $this->originals; }
}
