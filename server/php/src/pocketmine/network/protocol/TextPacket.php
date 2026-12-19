<?php
namespace pocketmine\network\protocol;

/* Layout read from the game's TextPacket::write (MCPE 0.11.1). */
class TextPacket extends DataPacket {
    const NETWORK_ID = Info::TEXT_PACKET;
    const TYPE_RAW = 0;
    const TYPE_CHAT = 1;
    const TYPE_TRANSLATION = 2;
    const TYPE_POPUP = 3;
    const TYPE_TIP = 4;

    public $type;
    public $source = "";
    public $message = "";
    public $parameters = [];

    public function encode() {
        $this->reset();
        $this->putByte((int) $this->type);
        switch ((int) $this->type) {
            case self::TYPE_CHAT:
                $this->putString((string) $this->source);
                $this->putString((string) $this->message);
                break;
            case self::TYPE_TRANSLATION:
                $this->putString((string) $this->message);
                $this->putByte(count($this->parameters));
                foreach ($this->parameters as $p) $this->putString((string) $p);
                break;
            default:   /* raw, popup, tip */
                $this->putString((string) $this->message);
        }
    }
}
