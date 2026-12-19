<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerAchievementAwardedEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $achievement;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->achievement = $args[1] ?? null;
    }
    public function getAchievement() { return $this->achievement; }
    public function setAchievement($value) { $this->achievement = $value; }
}
