<?php
namespace pocketmine\network\protocol;

class MovePlayerPacket extends DataPacket {
    const NETWORK_ID = Info::MOVE_PLAYER_PACKET;
    const MODE_NORMAL = 0;
    const MODE_RESET = 1;
    const MODE_ROTATION = 2;
    public $eid;
    public $x; public $y; public $z;
    public $yaw = 0.0; public $bodyYaw = null; public $pitch = 0.0;
    public $mode = self::MODE_NORMAL;
    public $onGround = true;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid);
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z);
        $this->putFloat($this->yaw);
        $this->putFloat($this->bodyYaw ?? $this->yaw);
        $this->putFloat($this->pitch);
        $this->putByte($this->mode);
        $this->putByte($this->onGround ? 1 : 0);
    }

    public function decode() {
        $this->eid = $this->getLong();
        $this->x = $this->getFloat(); $this->y = $this->getFloat(); $this->z = $this->getFloat();
        $this->yaw = $this->getFloat(); $this->bodyYaw = $this->getFloat(); $this->pitch = $this->getFloat();
        $this->mode = $this->getByte();
        $this->onGround = $this->getByte() > 0;
    }
}
