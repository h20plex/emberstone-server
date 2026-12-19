<?php
namespace pocketmine\level\generator\noise;

/*
 * Smooth random noise for world generators. Several layers ("octaves") are added up: each one twice as
 * fine as the last and `persistence` times as strong. `expansion` scales the coordinates (1/32: features
 * about 32 blocks wide). Emberstone's own; the numbers differ from PocketMine's, the kind of shapes don't.
 */
abstract class Noise {
    protected $octaves = 1;
    protected $persistence = 0.5;
    protected $expansion = 1.0;
    protected $offsetX = 0.0;
    protected $offsetY = 0.0;
    protected $offsetZ = 0.0;

    abstract public function getNoise2D($x, $z);
    abstract public function getNoise3D($x, $y, $z);

    public function noise2D($x, $z, $normalized = false) {
        $x *= $this->expansion; $z *= $this->expansion;
        $sum = 0.0; $amp = 1.0; $freq = 1.0; $max = 0.0;
        for ($i = 0; $i < $this->octaves; ++$i) {
            $sum += $this->getNoise2D($x * $freq, $z * $freq) * $amp;
            $max += $amp; $freq *= 2; $amp *= $this->persistence;
        }
        return $normalized && $max > 0 ? $sum / $max : $sum;
    }

    public function noise3D($x, $y, $z, $normalized = false) {
        $x *= $this->expansion; $y *= $this->expansion; $z *= $this->expansion;
        $sum = 0.0; $amp = 1.0; $freq = 1.0; $max = 0.0;
        for ($i = 0; $i < $this->octaves; ++$i) {
            $sum += $this->getNoise3D($x * $freq, $y * $freq, $z * $freq) * $amp;
            $max += $amp; $freq *= 2; $amp *= $this->persistence;
        }
        return $normalized && $max > 0 ? $sum / $max : $sum;
    }

    public static function linearLerp($x, $x1, $x2, $q0, $q1) { return $x1 == $x2 ? $q0 : (($x2 - $x) / ($x2 - $x1)) * $q0 + (($x - $x1) / ($x2 - $x1)) * $q1; }
    public static function lerp($x, $y, $z) { return $y + $x * ($z - $y); }
    public static function fade($x) { return $x * $x * $x * ($x * ($x * 6 - 15) + 10); }
    public static function grad($hash, $x, $y, $z) {
        $h = $hash & 15; $u = $h < 8 ? $x : $y; $v = $h < 4 ? $y : (($h === 12 || $h === 14) ? $x : $z);
        return (($h & 1) === 0 ? $u : -$u) + (($h & 2) === 0 ? $v : -$v);
    }

    /** [x][z] values for a whole area (every point worked out; sampleRate is accepted) */
    public static function getFastNoise2D(Noise $noise, $xSize, $zSize, $samplingRate, $x, $y, $z) {
        $out = [];
        for ($xx = 0; $xx < $xSize; ++$xx) for ($zz = 0; $zz < $zSize; ++$zz) $out[$xx][$zz] = $noise->noise2D($x + $xx, $z + $zz, true);
        return $out;
    }
    /** [x][z][y] values for a whole area */
    public static function getFastNoise3D(Noise $noise, $xSize, $ySize, $zSize, $xSamplingRate, $ySamplingRate, $zSamplingRate, $x, $y, $z) {
        $out = [];
        for ($xx = 0; $xx < $xSize; ++$xx) for ($zz = 0; $zz < $zSize; ++$zz) for ($yy = 0; $yy < $ySize; ++$yy)
            $out[$xx][$zz][$yy] = $noise->noise3D($x + $xx, $y + $yy, $z + $zz, true);
        return $out;
    }

    public function setOffset($x, $y, $z) { $this->offsetX = $x; $this->offsetY = $y; $this->offsetZ = $z; }
}
