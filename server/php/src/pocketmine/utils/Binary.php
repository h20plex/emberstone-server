<?php
namespace pocketmine\utils;

/* PocketMine's byte helpers: big-endian unless the name has an L (little-endian). */
class Binary {
    const BIG_ENDIAN = 0x00;
    const LITTLE_ENDIAN = 0x01;

    public static function readTriad($str) { return unpack("N", "\x00" . $str)[1]; }
    public static function writeTriad($v) { return substr(pack("N", $v), 1); }
    public static function readLTriad($str) { return unpack("V", $str . "\x00")[1]; }
    public static function writeLTriad($v) { return substr(pack("V", $v), 0, -1); }
    public static function readBool($b) { return $b !== "\x00"; }
    public static function writeBool($b) { return $b ? "\x01" : "\x00"; }
    public static function readByte($c, $signed = true) { $b = ord($c); return $signed && $b > 127 ? $b - 256 : $b; }
    public static function writeByte($c) { return chr($c & 0xff); }
    public static function readShort($str) { return unpack("n", $str)[1]; }
    public static function readSignedShort($str) { $v = unpack("n", $str)[1]; return $v >= 0x8000 ? $v - 0x10000 : $v; }
    public static function writeShort($v) { return pack("n", $v & 0xffff); }
    public static function readLShort($str) { return unpack("v", $str)[1]; }
    public static function readSignedLShort($str) { $v = unpack("v", $str)[1]; return $v >= 0x8000 ? $v - 0x10000 : $v; }
    public static function writeLShort($v) { return pack("v", $v & 0xffff); }
    public static function readInt($str) { $v = unpack("N", $str)[1]; return $v >= 0x80000000 ? $v - 0x100000000 : $v; }
    public static function writeInt($v) { return pack("N", $v & 0xffffffff); }
    public static function readLInt($str) { $v = unpack("V", $str)[1]; return $v >= 0x80000000 ? $v - 0x100000000 : $v; }
    public static function writeLInt($v) { return pack("V", $v & 0xffffffff); }
    public static function readFloat($str) { return unpack("G", $str)[1]; }
    public static function writeFloat($v) { return pack("G", (float) $v); }
    public static function readLFloat($str) { return unpack("g", $str)[1]; }
    public static function writeLFloat($v) { return pack("g", (float) $v); }
    public static function readDouble($str) { return unpack("E", $str)[1]; }
    public static function writeDouble($v) { return pack("E", (float) $v); }
    public static function readLDouble($str) { return unpack("e", $str)[1]; }
    public static function writeLDouble($v) { return pack("e", (float) $v); }
    public static function readLong($str) { return unpack("J", $str)[1]; }
    public static function writeLong($v) { return pack("J", (int) $v); }
    public static function readLLong($str) { return unpack("P", $str)[1]; }
    public static function writeLLong($v) { return pack("P", (int) $v); }
    public static function printFloat($v) { return preg_replace("/(\\.\\d+?)0+$/", "$1", sprintf("%F", $v)); }

    /* entity data: [key => [type, value]], as MCPE 0.11 reads it */
    public static function writeMetadata(array $data) {
        $m = "";
        foreach ($data as $key => $d) {
            $m .= chr((($d[0] & 0x07) << 5) | ($key & 0x1f));
            switch ($d[0]) {
                case 0: $m .= chr($d[1] & 0xff); break;
                case 1: $m .= self::writeLShort($d[1]); break;
                case 2: $m .= self::writeLInt($d[1]); break;
                case 3: $m .= self::writeLFloat($d[1]); break;
                case 4: $m .= self::writeLShort(strlen((string) $d[1])) . $d[1]; break;
                case 5: $m .= self::writeLShort($d[1][0]) . chr($d[1][1] & 0xff) . self::writeLShort($d[1][2]); break;
                case 6: case 7: for ($i = 0; $i < 3; $i++) $m .= self::writeLInt($d[1][$i]); break;
                case 8: $m .= self::writeLLong($d[1]); break;
            }
        }
        return $m . "\x7f";
    }
}
