<?php
namespace pocketmine\level\generator\noise;

use pocketmine\utils\Random;

/* Classic gradient noise; the permutation comes from the generator's Random, so a seed gives one world. */
class Perlin extends Noise {
    protected $perm = [];

    /**
     * new Perlin($random, $octaves, $persistence, $expansion = 1). Some older plugins pass five numbers
     * ($octaves, $persistence, $amplitude, $scale): then features are about $scale blocks wide.
     */
    public function __construct(Random $random, $octaves, $persistence, $expansion = 1, $scale = null) {
        $this->octaves = max(1, (int) $octaves);
        $this->persistence = (float) $persistence;
        $this->expansion = $scale !== null ? 1 / max(0.0001, (float) $scale) : (float) $expansion;
        $this->offsetX = $random->nextFloat() * 256;
        $this->offsetY = $random->nextFloat() * 256;
        $this->offsetZ = $random->nextFloat() * 256;
        $p = range(0, 255);
        for ($i = 255; $i > 0; --$i) {
            $j = $random->nextBoundedInt($i + 1);
            [$p[$i], $p[$j]] = [$p[$j], $p[$i]];
        }
        for ($i = 0; $i < 512; ++$i) $this->perm[$i] = $p[$i & 255];
    }

    public function getNoise2D($x, $z) { return $this->getNoise3D($x, 0, $z); }

    public function getNoise3D($x, $y, $z) {
        $x += $this->offsetX; $y += $this->offsetY; $z += $this->offsetZ;
        $fx = (int) floor($x); $fy = (int) floor($y); $fz = (int) floor($z);
        $X = $fx & 255; $Y = $fy & 255; $Z = $fz & 255;
        $x -= $fx; $y -= $fy; $z -= $fz;
        $u = self::fade($x); $v = self::fade($y); $w = self::fade($z);
        $p = $this->perm;
        $A = $p[$X] + $Y; $AA = $p[$A] + $Z; $AB = $p[$A + 1] + $Z;
        $B = $p[$X + 1] + $Y; $BA = $p[$B] + $Z; $BB = $p[$B + 1] + $Z;
        return self::lerp($w,
            self::lerp($v, self::lerp($u, self::grad($p[$AA], $x, $y, $z), self::grad($p[$BA], $x - 1, $y, $z)),
                           self::lerp($u, self::grad($p[$AB], $x, $y - 1, $z), self::grad($p[$BB], $x - 1, $y - 1, $z))),
            self::lerp($v, self::lerp($u, self::grad($p[$AA + 1], $x, $y, $z - 1), self::grad($p[$BA + 1], $x - 1, $y, $z - 1)),
                           self::lerp($u, self::grad($p[$AB + 1], $x, $y - 1, $z - 1), self::grad($p[$BB + 1], $x - 1, $y - 1, $z - 1))));
    }
}
