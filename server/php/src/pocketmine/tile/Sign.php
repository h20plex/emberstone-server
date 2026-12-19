<?php
namespace pocketmine\tile;

use emberstone\Bridge;

/* A sign: its 4 lines are read from the game and written back to everyone. */
class Sign extends Spawnable {
    /* PocketMine's NBT: Text1 to Text4 */
    protected function ncFromNBT($nbt) {
        if (isset($nbt['Text1']) || isset($nbt['Text2']) || isset($nbt['Text3']) || isset($nbt['Text4']))
            $this->setText((string) ($nbt['Text1'] ?? ''), (string) ($nbt['Text2'] ?? ''), (string) ($nbt['Text3'] ?? ''), (string) ($nbt['Text4'] ?? ''));
    }
    public function getText() {
        $r = Bridge::ask('sign', $this->ncWorld(), $this->x, $this->y, $this->z);
        if (($r[0] ?? '0') !== '1') return ["", "", "", ""];
        return [$r[1] ?? "", $r[2] ?? "", $r[3] ?? "", $r[4] ?? ""];
    }

    public function setText($line1 = "", $line2 = "", $line3 = "", $line4 = "") {
        Bridge::act('signtext', $this->ncWorld(), $this->x, $this->y, $this->z, (string) $line1, (string) $line2, (string) $line3, (string) $line4);
        return true;
    }

    /* later PocketMine names */
    public function getLine($i) { return $this->getText()[(int) $i] ?? ""; }
    public function setLine($i, $text) { $t = $this->getText(); $t[(int) $i] = (string) $text; return $this->setText(...$t); }
}
