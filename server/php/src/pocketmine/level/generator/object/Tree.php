<?php
namespace pocketmine\level\generator\object;

use emberstone\Bridge;
use pocketmine\block\Sapling;

/*
 * Trees for plugins (SkyBlock islands, lobby decoration): the game grows them itself, the way a sapling of
 * that kind grows, so they look like any tree in the world. Where there is no room, nothing changes.
 * $random is taken for PocketMine's signature; the game picks the shape.
 */
class Tree {
    public static function growTree($level, $x, $y, $z, $random = null, $type = Sapling::OAK) {
        if ($level instanceof \pocketmine\level\SimpleChunkManager) { self::drawTree($level, (int) $x, (int) $y, (int) $z, $random, (int) $type); return; }
        $world = is_object($level) && method_exists($level, 'ncWorld') ? $level->ncWorld() : '';
        Bridge::act('tree', $world, (int) $x, (int) $y, (int) $z, ((int) $type) & 7);
    }

    /* While a world generator builds chunks the game can't grow trees there: a plain tree of that wood
       (trunk 4 to 6 high, a round crown of leaves), only where there is air for it. */
    private static function drawTree($level, int $x, int $y, int $z, $random, int $type) {
        $wood = $type & 3;
        $height = 4 + ($random !== null && method_exists($random, 'nextBoundedInt') ? $random->nextBoundedInt(3) : 1);
        if ($y < 1 || $y + $height + 1 > 127) return;
        for ($i = 0; $i <= $height; ++$i) if ($level->getBlockIdAt($x, $y + $i, $z) !== 0) return;
        $ground = $level->getBlockIdAt($x, $y - 1, $z);
        if ($ground === 2) $level->setBlockIdAt($x, $y - 1, $z, 3);
        for ($yy = $y + $height - 3; $yy <= $y + $height; ++$yy) {
            $r = $yy >= $y + $height - 1 ? 1 : 2;
            for ($xx = -$r; $xx <= $r; ++$xx) for ($zz = -$r; $zz <= $r; ++$zz) {
                if (abs($xx) === $r && abs($zz) === $r && ($yy === $y + $height || ($random !== null && $random->nextBoundedInt(2) === 0))) continue;
                if ($level->getBlockIdAt($x + $xx, $yy, $z + $zz) !== 0) continue;
                $level->setBlockIdAt($x + $xx, $yy, $z + $zz, 18);
                $level->setBlockDataAt($x + $xx, $yy, $z + $zz, $wood);
            }
        }
        for ($i = 0; $i < $height; ++$i) { $level->setBlockIdAt($x, $y + $i, $z, 17); $level->setBlockDataAt($x, $y + $i, $z, $wood); }
    }
}
