<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's ExplodePacket::write (MCPE 0.11.1). */
class ExplodePacket extends DataPacket {
    const NETWORK_ID = Info::EXPLODE_PACKET;

    public $x;
    public $y;
    public $z;
    public $radius;
    public $records = [];   /* Vector3s, relative to the centre */

    public function encode() {
        $this->reset();
        $this->putFloat($this->x); $this->putFloat($this->y); $this->putFloat($this->z); $this->putFloat($this->radius);
        $this->putInt(count($this->records));
        foreach ($this->records as $r) { $this->putByte((int) $r->x); $this->putByte((int) $r->y); $this->putByte((int) $r->z); }
    }
}
