<?php
namespace pocketmine\event\block;

use pocketmine\block\Block;
use pocketmine\event\Cancellable;
use pocketmine\Player;

/* Fired when a player writes a sign. Cancel to refuse the text, setLine to change it. */
class SignChangeEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    private $player;
    private $lines;

    public function __construct(Block $theBlock, Player $thePlayer, array $theLines) {
        parent::__construct($theBlock);
        $this->player = $thePlayer;
        $this->lines = array_values($theLines + ["", "", "", ""]);
    }
    public function getPlayer() { return $this->player; }
    public function getLines() { return $this->lines; }
    public function getLine($index) { return $this->lines[(int) $index] ?? ""; }
    public function setLine($index, $line) { if ($index >= 0 && $index < 4) $this->lines[(int) $index] = (string) $line; }
    public function setLines(array $lines) { $this->lines = array_values($lines + ["", "", "", ""]); }
}
