<?php
namespace pocketmine\math;

class Vector3 {
    const SIDE_DOWN = 0;
    const SIDE_UP = 1;
    const SIDE_NORTH = 2;
    const SIDE_SOUTH = 3;
    const SIDE_WEST = 4;
    const SIDE_EAST = 5;

    public $x;
    public $y;
    public $z;

    public function __construct($x = 0, $y = 0, $z = 0) { $this->x = $x; $this->y = $y; $this->z = $z; }

    public function getX() { return $this->x; }
    public function getY() { return $this->y; }
    public function getZ() { return $this->z; }
    public function getFloorX() { return (int) floor($this->getX()); }
    public function getFloorY() { return (int) floor($this->getY()); }
    public function getFloorZ() { return (int) floor($this->getZ()); }
    public function getRight() { return $this->getX(); }
    public function getUp() { return $this->getY(); }
    public function getForward() { return $this->getZ(); }
    public function getSouth() { return $this->getX(); }
    public function getWest() { return $this->getZ(); }

    public function add($x, $y = 0, $z = 0) {
        if ($x instanceof Vector3) return new Vector3($this->getX() + $x->getX(), $this->getY() + $x->getY(), $this->getZ() + $x->getZ());
        return new Vector3($this->getX() + $x, $this->getY() + $y, $this->getZ() + $z);
    }

    public function subtract($x = 0, $y = 0, $z = 0) {
        if ($x instanceof Vector3) return $this->add(-$x->getX(), -$x->getY(), -$x->getZ());
        return $this->add(-$x, -$y, -$z);
    }

    public function multiply($n) { return new Vector3($this->getX() * $n, $this->getY() * $n, $this->getZ() * $n); }
    public function divide($n) { return new Vector3($this->getX() / $n, $this->getY() / $n, $this->getZ() / $n); }
    public function ceil() { return new Vector3((int) ceil($this->getX()), (int) ceil($this->getY()), (int) ceil($this->getZ())); }
    public function floor() { return new Vector3($this->getFloorX(), $this->getFloorY(), $this->getFloorZ()); }
    public function round() { return new Vector3((int) round($this->getX()), (int) round($this->getY()), (int) round($this->getZ())); }
    public function abs() { return new Vector3(abs($this->getX()), abs($this->getY()), abs($this->getZ())); }

    public function getSide($side, $step = 1) {
        switch ((int) $side) {
            case self::SIDE_DOWN: return new Vector3($this->getX(), $this->getY() - $step, $this->getZ());
            case self::SIDE_UP: return new Vector3($this->getX(), $this->getY() + $step, $this->getZ());
            case self::SIDE_NORTH: return new Vector3($this->getX(), $this->getY(), $this->getZ() - $step);
            case self::SIDE_SOUTH: return new Vector3($this->getX(), $this->getY(), $this->getZ() + $step);
            case self::SIDE_WEST: return new Vector3($this->getX() - $step, $this->getY(), $this->getZ());
            case self::SIDE_EAST: return new Vector3($this->getX() + $step, $this->getY(), $this->getZ());
        }
        return $this;
    }

    public static function getOppositeSide($side) { return ((int) $side) ^ 1; }

    public function distance(Vector3 $pos) { return sqrt($this->distanceSquared($pos)); }

    public function distanceSquared(Vector3 $pos) {
        return pow($this->getX() - $pos->getX(), 2) + pow($this->getY() - $pos->getY(), 2) + pow($this->getZ() - $pos->getZ(), 2);
    }

    public function maxPlainDistance($x = 0, $z = 0) {
        if ($x instanceof Vector3) return $this->maxPlainDistance($x->getX(), $x->getZ());
        return max(abs($this->getX() - $x), abs($this->getZ() - $z));
    }

    public function length() { return sqrt($this->lengthSquared()); }
    public function lengthSquared() { return $this->getX() ** 2 + $this->getY() ** 2 + $this->getZ() ** 2; }

    public function normalize() {
        $len = $this->lengthSquared();
        return $len > 0 ? $this->divide(sqrt($len)) : new Vector3(0, 0, 0);
    }

    public function dot(Vector3 $v) { return $this->getX() * $v->getX() + $this->getY() * $v->getY() + $this->getZ() * $v->getZ(); }

    public function cross(Vector3 $v) {
        return new Vector3($this->getY() * $v->getZ() - $this->getZ() * $v->getY(), $this->getZ() * $v->getX() - $this->getX() * $v->getZ(), $this->getX() * $v->getY() - $this->getY() * $v->getX());
    }

    public function equals(Vector3 $v) { return $this->getX() == $v->getX() && $this->getY() == $v->getY() && $this->getZ() == $v->getZ(); }

    public function setComponents($x, $y, $z) { $this->x = $x; $this->y = $y; $this->z = $z; return $this; }

    public function __toString() { return "Vector3(x=" . $this->getX() . ",y=" . $this->getY() . ",z=" . $this->getZ() . ")"; }
}
