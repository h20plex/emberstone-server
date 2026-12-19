<?php
namespace pocketmine\event\block;

use pocketmine\block\Block;
use pocketmine\event\Cancellable;
use pocketmine\item\Item;
use pocketmine\Player;

class BlockBreakEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    protected $player;
    protected $item;
    protected $instaBreak = false;
    protected $blockDrops = [];

    public function __construct(Player $player, Block $block, Item $item, $instaBreak = false) {
        $this->block = $block;
        $this->item = $item;
        $this->player = $player;
        $this->instaBreak = (bool) $instaBreak;
    }

    public function getPlayer() { return $this->player; }
    public function getItem() { return $this->item; }
    public function getInstaBreak() { return $this->instaBreak; }
    public function setInstaBreak($instaBreak) { $this->instaBreak = (bool) $instaBreak; }
    protected $ncDropsSet = false;
    /** [[id, meta, count], ...] (or Items): what the block drops; the game's own list */
    public function getDrops() { return $this->blockDrops; }
    public function setDrops(array $drops) { $this->blockDrops = $drops; $this->ncDropsSet = true; }
    /** @internal the game's drops, before plugins see them */
    public function ncGameDrops(array $drops) { $this->blockDrops = $drops; }
    /** @internal "id:aux:count ..." if a plugin set the drops, else null */
    public function ncChangedDrops() {
        if (!$this->ncDropsSet) return null;
        $out = [];
        foreach ($this->blockDrops as $d) {
            if ($d instanceof Item) $d = [$d->getId(), $d->getDamage(), $d->getCount()];
            if (!is_array($d) || count($d) < 1) continue;
            $count = (int) ($d[2] ?? 1);
            if ((int) $d[0] > 0 && $count > 0) $out[] = (int) $d[0] . ':' . (int) ($d[1] ?? 0) . ':' . $count;
        }
        return implode(' ', $out);
    }
}
