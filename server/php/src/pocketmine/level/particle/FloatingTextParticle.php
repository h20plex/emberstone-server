<?php
namespace pocketmine\level\particle;

use pocketmine\math\Vector3;
use pocketmine\network\protocol\AddPlayerPacket;
use pocketmine\network\protocol\RemovePlayerPacket;

/* Words hanging in the air: an invisible, still player-shaped entity that only shows its name tag. Sending it again moves or
   changes it; setInvisible(true) and sending again takes it away. */
class FloatingTextParticle extends Particle {
    private static $next = 0;
    protected $text, $title, $entityId = null, $invisible = false;

    public function __construct(Vector3 $pos, $text, $title = "") {
        parent::__construct($pos->x, $pos->y, $pos->z);
        $this->text = (string) $text;
        $this->title = (string) $title;
    }
    public function getText() { return $this->text; }
    public function setText($text) { $this->text = (string) $text; }
    public function getTitle() { return $this->title; }
    public function setTitle($title) { $this->title = (string) $title; }
    public function isInvisible() { return $this->invisible; }
    public function setInvisible($value = true) { $this->invisible = (bool) $value; }

    public function encode() {
        $out = [];
        if ($this->entityId === null) {
            $this->entityId = 0x7f000000 + (++self::$next);   /* far from the game's own entity ids */
        } else {
            $pk = new RemovePlayerPacket;
            $pk->eid = $this->entityId;
            $pk->clientID = $this->entityId;
            $out[] = $pk;
        }
        if (!$this->invisible) {
            /* an invisible, immobile player-shaped entity named with the text: the 0.11 client draws its name, and
               leaves invisible/immobile players out of the player list (PauseScreen::rebuildPlayerList) */
            $pk = new AddPlayerPacket;
            $pk->clientID = $this->entityId;
            $pk->eid = $this->entityId;
            $pk->username = $this->title . ($this->text !== "" ? "\n" . $this->text : "");
            $pk->x = $this->x; $pk->y = $this->y - 1.62; $pk->z = $this->z;
            $pk->skin = str_repeat("\0", 64 * 32 * 4);
            $pk->metadata = [
                0 => [0, 1 << 5],          /* invisible */
                2 => [4, $pk->username],   /* name tag */
                3 => [0, 1],               /* always show it */
                15 => [0, 1],              /* doesn't move */
            ];
            $out[] = $pk;
        }
        return $out;
    }
}
