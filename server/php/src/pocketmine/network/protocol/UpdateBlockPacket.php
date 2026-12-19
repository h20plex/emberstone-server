<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's UpdateBlockPacket::write (MCPE 0.11.1). */
class UpdateBlockPacket extends DataPacket {
    const NETWORK_ID = Info::UPDATE_BLOCK_PACKET;
    const FLAG_NONE = 0b0000;
    const FLAG_NEIGHBORS = 0b0001;
    const FLAG_NETWORK = 0b0010;
    const FLAG_NOGRAPHIC = 0b0100;
    const FLAG_PRIORITY = 0b1000;
    const FLAG_ALL = self::FLAG_NEIGHBORS | self::FLAG_NETWORK;
    const FLAG_ALL_PRIORITY = self::FLAG_ALL | self::FLAG_PRIORITY;

    public $records = [];   /* each: [x, z, y, id, meta, flags] */

    public function encode() {
        $this->reset();
        $this->putInt(count($this->records));
        foreach ($this->records as $r) {
            $this->putInt((int) $r[0]); $this->putInt((int) $r[1]); $this->putByte((int) $r[2]);
            $this->putByte((int) $r[3]); $this->putByte((((int) ($r[5] ?? self::FLAG_ALL)) << 4) | ((int) $r[4] & 0x0f));
        }
    }
}
