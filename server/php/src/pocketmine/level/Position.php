<?php
namespace pocketmine\level;

use pocketmine\math\Vector3;
use pocketmine\Server;

class Position extends Vector3 {
    /** @var Level */
    public $level = null;

    public function __construct($x = 0, $y = 0, $z = 0, ?Level $level = null) {
        parent::__construct($x, $y, $z);
        $this->level = $level;
    }

    public static function fromObject(Vector3 $pos, ?Level $level = null) { return new Position($pos->getX(), $pos->getY(), $pos->getZ(), $level); }

    public function getLevel() { return $this->level ?? Server::getInstance()->getDefaultLevel(); }
    public function setLevel(Level $level) { $this->level = $level; return $this; }
    public function isValid() { return true; }

    public function getSide($side, $step = 1) {
        $v = parent::getSide($side, $step);
        return new Position($v->x, $v->y, $v->z, $this->getLevel());
    }

    public function __toString() { return "Position(level=" . $this->getLevel()->getName() . ",x=" . $this->getX() . ",y=" . $this->getY() . ",z=" . $this->getZ() . ")"; }
}
