<?php
namespace pocketmine\level;

use pocketmine\math\Vector3;

class Location extends Position {
    public $yaw;
    public $pitch;

    public function __construct($x = 0, $y = 0, $z = 0, $yaw = 0.0, $pitch = 0.0, ?Level $level = null) {
        parent::__construct($x, $y, $z, $level);
        $this->yaw = $yaw;
        $this->pitch = $pitch;
    }

    public static function fromObject(Vector3 $pos, ?Level $level = null, $yaw = 0.0, $pitch = 0.0) {
        return new Location($pos->getX(), $pos->getY(), $pos->getZ(), $yaw, $pitch, $level);
    }

    public function getYaw() { return $this->yaw; }
    public function getPitch() { return $this->pitch; }
}
