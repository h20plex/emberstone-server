<?php
namespace pocketmine\event\entity;

use pocketmine\event\Cancellable;

/* Fired when a plugin heals a player (Player::heal). Natural regeneration is the game's own and not reported yet. */
class EntityRegainHealthEvent extends EntityEvent implements Cancellable {
    public static $handlerList = null;
    const CAUSE_REGEN = 0;
    const CAUSE_EATING = 1;
    const CAUSE_MAGIC = 2;
    const CAUSE_CUSTOM = 3;
    protected $amount;
    protected $regainReason;
    public function __construct(...$args) {
        $this->entity = $args[0] ?? null;
        $this->amount = $args[1] ?? null;
        $this->regainReason = $args[2] ?? null;
    }
    public function getAmount() { return $this->amount; }
    public function setAmount($value) { $this->amount = $value; }
    public function getRegainReason() { return $this->regainReason; }
    public function setRegainReason($value) { $this->regainReason = $value; }
}
