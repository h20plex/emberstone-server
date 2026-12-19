<?php
namespace pocketmine\event\player;

use pocketmine\event\entity\EntityDeathEvent;
use pocketmine\Player;

/* Fired when a player dies. setDrops([]) keeps their items from dropping. */
class PlayerDeathEvent extends EntityDeathEvent {
    public static $handlerList = null;
    private $deathMessage;

    public function __construct(Player $entity, array $drops, $deathMessage) {
        parent::__construct($entity, $drops);
        $this->deathMessage = $deathMessage;
    }
    public function getEntity() { return $this->entity; }
    public function getPlayer() { return $this->entity; }
    public function getDeathMessage() { return $this->deathMessage; }
    public function setDeathMessage($deathMessage) { $this->deathMessage = $deathMessage; }
    private $keepInventory = false;
    /* true = they keep everything they carry (nothing drops) */
    public function getKeepInventory() { return $this->keepInventory; }
    public function setKeepInventory($keep) { $this->keepInventory = (bool) $keep; }
}
