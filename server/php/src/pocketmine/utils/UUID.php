<?php
/* A player's unique id, as PocketMine 1.5 has it (Player::getUniqueId()).
   Emberstone makes it from the player's name, so it stays the same for a name. */
namespace pocketmine\utils;

class UUID {
    private $parts = [0, 0, 0, 0];
    private $version = null;

    public function __construct($part1 = 0, $part2 = 0, $part3 = 0, $part4 = 0, $version = null) {
        $this->parts = [(int) $part1 & 0xffffffff, (int) $part2 & 0xffffffff, (int) $part3 & 0xffffffff, (int) $part4 & 0xffffffff];
        $this->version = $version === null ? ($this->parts[1] & 0xf000) >> 12 : (int) $version;
    }

    public function getVersion() { return $this->version; }

    public function equals(UUID $uuid) { return $uuid->parts === $this->parts; }

    /** "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx" (dashes optional) */
    public static function fromString($uuid, $version = null) {
        $hex = str_replace('-', '', trim((string) $uuid));
        return self::fromBinary((string) @hex2bin(str_pad(substr($hex, 0, 32), 32, '0')), $version);
    }

    public static function fromBinary($uuid, $version = null) {
        $uuid = str_pad(substr((string) $uuid, 0, 16), 16, "\0");
        $p = array_values(unpack('N4', $uuid));
        return new UUID($p[0], $p[1], $p[2], $p[3], $version);
    }

    /** the same data always gives the same id (a version 3 UUID) */
    public static function fromData(...$data) {
        return self::fromBinary(md5(implode($data), true), 3);
    }

    public static function fromRandom() {
        return self::fromData(random_bytes(16), (string) microtime(true), (string) mt_rand());
    }

    public function toBinary() { return pack('N4', $this->parts[0], $this->parts[1], $this->parts[2], $this->parts[3]); }

    public function toString() {
        $hex = bin2hex($this->toBinary());
        return substr($hex, 0, 8) . '-' . substr($hex, 8, 4) . '-' . substr($hex, 12, 4) . '-' . substr($hex, 16, 4) . '-' . substr($hex, 20, 12);
    }

    public function __toString() { return $this->toString(); }

    public function getPart($partNumber) {
        if ($partNumber < 0 || $partNumber > 3) throw new \InvalidArgumentException("Invalid UUID part index $partNumber");
        return $this->parts[$partNumber];
    }
}
