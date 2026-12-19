<?php
namespace pocketmine\level\generator\noise;

/* Simplex noise: smoother and cheaper than Perlin's grid, same use. Emberstone's own implementation. */
class Simplex extends Perlin {
    private const F2 = 0.36602540378443865;   /* (sqrt(3) - 1) / 2 */
    private const G2 = 0.21132486540518713;   /* (3 - sqrt(3)) / 6 */
    private const G3 = 1 / 6;
    private const GRAD3 = [[1,1,0],[-1,1,0],[1,-1,0],[-1,-1,0],[1,0,1],[-1,0,1],[1,0,-1],[-1,0,-1],[0,1,1],[0,-1,1],[0,1,-1],[0,-1,-1]];

    public function getNoise2D($x, $y) {
        $x += $this->offsetX; $y += $this->offsetY;
        $s = ($x + $y) * self::F2;
        $i = (int) floor($x + $s); $j = (int) floor($y + $s);
        $t = ($i + $j) * self::G2;
        $x0 = $x - ($i - $t); $y0 = $y - ($j - $t);
        [$i1, $j1] = $x0 > $y0 ? [1, 0] : [0, 1];
        $x1 = $x0 - $i1 + self::G2; $y1 = $y0 - $j1 + self::G2;
        $x2 = $x0 - 1 + 2 * self::G2; $y2 = $y0 - 1 + 2 * self::G2;
        $ii = $i & 255; $jj = $j & 255; $p = $this->perm;
        $n = 0.0;
        foreach ([[$x0, $y0, $p[$ii + $p[$jj]]], [$x1, $y1, $p[$ii + $i1 + $p[$jj + $j1]]], [$x2, $y2, $p[$ii + 1 + $p[$jj + 1]]]] as [$dx, $dy, $h]) {
            $t = 0.5 - $dx * $dx - $dy * $dy;
            if ($t > 0) { $g = self::GRAD3[$h % 12]; $t *= $t; $n += $t * $t * ($g[0] * $dx + $g[1] * $dy); }
        }
        return 70.0 * $n;
    }

    public function getNoise3D($x, $y, $z) {
        $x += $this->offsetX; $y += $this->offsetY; $z += $this->offsetZ;
        $s = ($x + $y + $z) / 3;
        $i = (int) floor($x + $s); $j = (int) floor($y + $s); $k = (int) floor($z + $s);
        $t = ($i + $j + $k) * self::G3;
        $x0 = $x - ($i - $t); $y0 = $y - ($j - $t); $z0 = $z - ($k - $t);
        if ($x0 >= $y0) {
            if ($y0 >= $z0) { $a = [1,0,0]; $b = [1,1,0]; }
            elseif ($x0 >= $z0) { $a = [1,0,0]; $b = [1,0,1]; }
            else { $a = [0,0,1]; $b = [1,0,1]; }
        } else {
            if ($y0 < $z0) { $a = [0,0,1]; $b = [0,1,1]; }
            elseif ($x0 < $z0) { $a = [0,1,0]; $b = [0,1,1]; }
            else { $a = [0,1,0]; $b = [1,1,0]; }
        }
        $ii = $i & 255; $jj = $j & 255; $kk = $k & 255; $p = $this->perm;
        $corners = [
            [$x0, $y0, $z0, $p[$ii + $p[$jj + $p[$kk]]]],
            [$x0 - $a[0] + self::G3, $y0 - $a[1] + self::G3, $z0 - $a[2] + self::G3, $p[$ii + $a[0] + $p[$jj + $a[1] + $p[$kk + $a[2]]]]],
            [$x0 - $b[0] + 2 * self::G3, $y0 - $b[1] + 2 * self::G3, $z0 - $b[2] + 2 * self::G3, $p[$ii + $b[0] + $p[$jj + $b[1] + $p[$kk + $b[2]]]]],
            [$x0 - 1 + 0.5, $y0 - 1 + 0.5, $z0 - 1 + 0.5, $p[$ii + 1 + $p[$jj + 1 + $p[$kk + 1]]]],
        ];
        $n = 0.0;
        foreach ($corners as [$dx, $dy, $dz, $h]) {
            $t = 0.6 - $dx * $dx - $dy * $dy - $dz * $dz;
            if ($t > 0) { $g = self::GRAD3[$h % 12]; $t *= $t; $n += $t * $t * ($g[0] * $dx + $g[1] * $dy + $g[2] * $dz); }
        }
        return 32.0 * $n;
    }
}
