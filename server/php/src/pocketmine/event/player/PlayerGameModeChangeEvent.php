<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerGameModeChangeEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $newGamemode;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->newGamemode = $args[1] ?? null;
    }
    public function getNewGamemode() { return $this->newGamemode; }
    public function setNewGamemode($value) { $this->newGamemode = $value; }
}
