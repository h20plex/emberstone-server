<?php
namespace pocketmine\network\protocol;

use pocketmine\utils\Binary;

/* Shows a player (or a player-shaped NPC). Layout from the game's AddPlayerPacket::write. */
class AddPlayerPacket extends DataPacket {
    const NETWORK_ID = Info::ADD_PLAYER_PACKET;
    public $clientID;
    public $username;
    public $eid;
    public $x; public $y; public $z;
    public $speedX = 0.0; public $speedY = 0.0; public $speedZ = 0.0;
    public $pitch = 0.0; public $yaw = 0.0; public $headYaw = null;
    public $item;
    public $metadata = [];
    public $slim = false;
    public $skin = "";

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->clientID);
        $this->putString((string) $this->username);
        $this->putLong((int) $this->eid);
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z);
        $this->putFloat($this->speedX); $this->putFloat($this->speedY); $this->putFloat($this->speedZ);
        $this->putFloat($this->yaw);
        $this->putFloat($this->headYaw ?? $this->yaw);
        $this->putFloat($this->pitch);
        $this->putShort($this->item !== null ? $this->item->getId() : 0);
        $this->putShort($this->item !== null ? $this->item->getDamage() : 0);
        $this->putByte($this->slim ? 1 : 0);
        $this->putString((string) $this->skin);
        $this->put(Binary::writeMetadata($this->metadata));
    }
}
