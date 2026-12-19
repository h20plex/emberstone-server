<?php
namespace pocketmine\math;

/* A box lined up with the world axes: areas, hit boxes, "is this point inside". */
class AxisAlignedBB {
    public $minX, $minY, $minZ, $maxX, $maxY, $maxZ;

    public function __construct($minX, $minY, $minZ, $maxX, $maxY, $maxZ) { $this->setBounds($minX, $minY, $minZ, $maxX, $maxY, $maxZ); }

    public function setBounds($minX, $minY, $minZ, $maxX, $maxY, $maxZ) {
        $this->minX = $minX; $this->minY = $minY; $this->minZ = $minZ;
        $this->maxX = $maxX; $this->maxY = $maxY; $this->maxZ = $maxZ;
        return $this;
    }
    public function setBB(AxisAlignedBB $bb) { return $this->setBounds($bb->minX, $bb->minY, $bb->minZ, $bb->maxX, $bb->maxY, $bb->maxZ); }

    /** a copy stretched in the direction of the movement */
    public function addCoord($x, $y, $z) {
        $b = clone $this;
        if ($x < 0) $b->minX += $x; elseif ($x > 0) $b->maxX += $x;
        if ($y < 0) $b->minY += $y; elseif ($y > 0) $b->maxY += $y;
        if ($z < 0) $b->minZ += $z; elseif ($z > 0) $b->maxZ += $z;
        return $b;
    }
    /** a copy grown on every side */
    public function grow($x, $y, $z) { return new AxisAlignedBB($this->minX - $x, $this->minY - $y, $this->minZ - $z, $this->maxX + $x, $this->maxY + $y, $this->maxZ + $z); }
    /** grown on every side, in place */
    public function expand($x, $y, $z) { $this->minX -= $x; $this->minY -= $y; $this->minZ -= $z; $this->maxX += $x; $this->maxY += $y; $this->maxZ += $z; return $this; }
    /** moved, in place */
    public function offset($x, $y, $z) { $this->minX += $x; $this->minY += $y; $this->minZ += $z; $this->maxX += $x; $this->maxY += $y; $this->maxZ += $z; return $this; }
    /** a copy shrunk on every side */
    public function shrink($x, $y, $z) { return new AxisAlignedBB($this->minX + $x, $this->minY + $y, $this->minZ + $z, $this->maxX - $x, $this->maxY - $y, $this->maxZ - $z); }
    /** shrunk on every side, in place */
    public function contract($x, $y, $z) { $this->minX += $x; $this->minY += $y; $this->minZ += $z; $this->maxX -= $x; $this->maxY -= $y; $this->maxZ -= $z; return $this; }
    /** a moved copy */
    public function getOffsetBoundingBox($x, $y, $z) { return new AxisAlignedBB($this->minX + $x, $this->minY + $y, $this->minZ + $z, $this->maxX + $x, $this->maxY + $y, $this->maxZ + $z); }

    /** how far this box can move along x before hitting $bb (for sliding collisions) */
    public function calculateXOffset(AxisAlignedBB $bb, $x) {
        if ($bb->maxY <= $this->minY || $bb->minY >= $this->maxY || $bb->maxZ <= $this->minZ || $bb->minZ >= $this->maxZ) return $x;
        if ($x > 0 && $bb->maxX <= $this->minX) { $d = $this->minX - $bb->maxX; if ($d < $x) $x = $d; }
        if ($x < 0 && $bb->minX >= $this->maxX) { $d = $this->maxX - $bb->minX; if ($d > $x) $x = $d; }
        return $x;
    }
    public function calculateYOffset(AxisAlignedBB $bb, $y) {
        if ($bb->maxX <= $this->minX || $bb->minX >= $this->maxX || $bb->maxZ <= $this->minZ || $bb->minZ >= $this->maxZ) return $y;
        if ($y > 0 && $bb->maxY <= $this->minY) { $d = $this->minY - $bb->maxY; if ($d < $y) $y = $d; }
        if ($y < 0 && $bb->minY >= $this->maxY) { $d = $this->maxY - $bb->minY; if ($d > $y) $y = $d; }
        return $y;
    }
    public function calculateZOffset(AxisAlignedBB $bb, $z) {
        if ($bb->maxX <= $this->minX || $bb->minX >= $this->maxX || $bb->maxY <= $this->minY || $bb->minY >= $this->maxY) return $z;
        if ($z > 0 && $bb->maxZ <= $this->minZ) { $d = $this->minZ - $bb->maxZ; if ($d < $z) $z = $d; }
        if ($z < 0 && $bb->minZ >= $this->maxZ) { $d = $this->maxZ - $bb->minZ; if ($d > $z) $z = $d; }
        return $z;
    }

    public function intersectsWith(AxisAlignedBB $bb) {
        return $bb->maxX > $this->minX && $bb->minX < $this->maxX
            && $bb->maxY > $this->minY && $bb->minY < $this->maxY
            && $bb->maxZ > $this->minZ && $bb->minZ < $this->maxZ;
    }
    public function isVectorInside(Vector3 $v) {
        return $v->x > $this->minX && $v->x < $this->maxX && $v->y > $this->minY && $v->y < $this->maxY && $v->z > $this->minZ && $v->z < $this->maxZ;
    }
    public function isVectorInYZ(Vector3 $v) { return $v->y >= $this->minY && $v->y <= $this->maxY && $v->z >= $this->minZ && $v->z <= $this->maxZ; }
    public function isVectorInXZ(Vector3 $v) { return $v->x >= $this->minX && $v->x <= $this->maxX && $v->z >= $this->minZ && $v->z <= $this->maxZ; }
    public function isVectorInXY(Vector3 $v) { return $v->x >= $this->minX && $v->x <= $this->maxX && $v->y >= $this->minY && $v->y <= $this->maxY; }
    public function getAverageEdgeLength() { return ($this->maxX - $this->minX + $this->maxY - $this->minY + $this->maxZ - $this->minZ) / 3; }

    public function __toString() { return "AxisAlignedBB({$this->minX}, {$this->minY}, {$this->minZ}, {$this->maxX}, {$this->maxY}, {$this->maxZ})"; }
}
