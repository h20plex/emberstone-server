<?php
namespace pocketmine\network\protocol;

use pocketmine\utils\Binary;

/* Layout read from the game's AddEntityPacket::write (MCPE 0.11.1). */
class AddEntityPacket extends DataPacket {
    const NETWORK_ID = Info::ADD_ENTITY_PACKET;

    public $eid;
    public $type;
    public $x;
    public $y;
    public $z;
    public $speedX = 0.0;
    public $speedY = 0.0;
    public $speedZ = 0.0;
    public $yaw = 0.0;
    public $pitch = 0.0;
    public $metadata = [];
    public $links = [];

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->putInt((int) $this->type);
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z);
        $this->putFloat($this->speedX); $this->putFloat($this->speedY); $this->putFloat($this->speedZ);
        $this->putFloat($this->yaw); $this->putFloat($this->pitch);
        $this->put(Binary::writeMetadata($this->metadata));
        $this->putShort(count($this->links));
        foreach ($this->links as $l) { $this->putLong((int) $l[0]); $this->putLong((int) $l[1]); $this->putByte((int) $l[2]); }
    }
}
