<?php
namespace pocketmine\event\block;

use pocketmine\event\Cancellable;

/* The game is about to update a block (a neighbour changed, or water/lava/crops ticking). Cancel = skip that update. */
class BlockUpdateEvent extends BlockEvent implements Cancellable {
    public static $handlerList = null;
    public function __construct(...$args) {
        $this->block = $args[0] ?? null;
    }
}
