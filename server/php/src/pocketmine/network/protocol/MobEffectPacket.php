<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's MobEffectPacket::write (MCPE 0.11.1). */
class MobEffectPacket extends DataPacket {
    const NETWORK_ID = Info::MOB_EFFECT_PACKET;
    const EVENT_ADD = 1;
    const EVENT_MODIFY = 2;
    const EVENT_REMOVE = 3;

    public $eid;
    public $eventId;
    public $effectId;
    public $amplifier = 0;
    public $particles = true;
    public $duration = 0;

    public function encode() {
        $this->reset();
        $this->putLong((int) $this->eid); $this->putByte((int) $this->eventId); $this->putByte((int) $this->effectId); $this->putByte((int) $this->amplifier); $this->putByte($this->particles ? 1 : 0); $this->putInt((int) $this->duration);
    }
}
