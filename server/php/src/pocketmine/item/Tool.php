<?php
namespace pocketmine\item;

/* Swords, shovels, pickaxes, axes, hoes, shears, bow, flint and steel. */
abstract class Tool extends Item {
    const TIER_WOODEN = 1;
    const TIER_GOLD = 2;
    const TIER_STONE = 3;
    const TIER_IRON = 4;
    const TIER_DIAMOND = 5;

    const TYPE_NONE = 0;
    const TYPE_SWORD = 1;
    const TYPE_SHOVEL = 2;
    const TYPE_PICKAXE = 3;
    const TYPE_AXE = 4;
    const TYPE_SHEARS = 5;

    public function getMaxStackSize() { return 1; }
    public function isUnbreakable() { return false; }
    public function useOn($object) {
        if ($this->getMaxDurability() > 0) $this->setDamage($this->getDamage() + 1);
        return true;
    }
}
