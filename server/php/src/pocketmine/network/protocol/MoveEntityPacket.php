<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's MoveEntityPacket::write (MCPE 0.11.1). */
class MoveEntityPacket extends DataPacket {
    const NETWORK_ID = Info::MOVE_ENTITY_PACKET;

    public $entities = [];   /* each: [eid, x, y, z, yaw, headYaw, pitch] */

    public function encode() {
        $this->reset();
        $this->putInt(count($this->entities));
        foreach ($this->entities as $d) {
            $this->putLong((int) $d[0]);
            for ($i = 1; $i <= 6; ++$i) $this->putFloat((float) ($d[$i] ?? 0));
        }
    }
}
