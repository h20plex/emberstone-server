<?php
namespace pocketmine\event\entity;

use pocketmine\entity\Entity;

class EntityDamageByEntityEvent extends EntityDamageEvent {
    private $damager;
    private $knockBack;

    public function __construct(Entity $damager, Entity $entity, $cause, $damage, $knockBack = 0.4) {
        $this->damager = $damager;
        $this->knockBack = $knockBack;
        parent::__construct($entity, $cause, $damage);
    }

    public function getDamager() { return $this->damager; }
    public function getKnockBack() { return $this->knockBack; }
    public function setKnockBack($knockBack) { $this->knockBack = $knockBack; }
}
