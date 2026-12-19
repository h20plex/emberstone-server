<?php
namespace pocketmine\item;

/* Helmets, chestplates, leggings and boots. */
abstract class Armor extends Item {
    public function getMaxStackSize() { return 1; }
}
