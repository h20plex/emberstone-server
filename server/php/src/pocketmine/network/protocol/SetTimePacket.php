<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's SetTimePacket::write (MCPE 0.11.1). */
class SetTimePacket extends DataPacket {
    const NETWORK_ID = Info::SET_TIME_PACKET;

    public $time;
    public $started = true;

    public function encode() {
        $this->reset();
        /* the game counts 19200 ticks a day, PocketMine plugins count 24000; the running flag is a single bit */
        $this->putInt((int) ((int) $this->time * 19200 / 24000)); $this->putByte($this->started ? 0x80 : 0);
    }
}
