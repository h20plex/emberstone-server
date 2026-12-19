<?php
namespace pocketmine\nbt;

use pocketmine\nbt\tag;

/* Reads and writes NBT, Minecraft's data format. Pocket Edition uses little-endian (the default here). */
class NBT {
    const LITTLE_ENDIAN = 0;
    const BIG_ENDIAN = 1;
    const TAG_End = 0;
    const TAG_Byte = 1;
    const TAG_Short = 2;
    const TAG_Int = 3;
    const TAG_Long = 4;
    const TAG_Float = 5;
    const TAG_Double = 6;
    const TAG_ByteArray = 7;
    const TAG_String = 8;
    const TAG_Enum = 9;
    const TAG_Compound = 10;
    const TAG_IntArray = 11;

    public $buffer = "";
    private $offset = 0;
    public $endianness;
    private $data;

    public function __construct($endianness = self::LITTLE_ENDIAN) { $this->endianness = $endianness & 0x01; }

    public static function createTag($type) {
        switch ((int) $type) {
            case self::TAG_End: return new tag\End;
            case self::TAG_Byte: return new tag\Byte;
            case self::TAG_Short: return new tag\Short;
            case self::TAG_Int: return new tag\IntTag;
            case self::TAG_Long: return new tag\Long;
            case self::TAG_Float: return new tag\FloatTag;
            case self::TAG_Double: return new tag\Double;
            case self::TAG_ByteArray: return new tag\ByteArray;
            case self::TAG_String: return new tag\StringTag;
            case self::TAG_Enum: return new tag\Enum;
            case self::TAG_Compound: return new tag\Compound;
            case self::TAG_IntArray: return new tag\IntArray;
        }
        return null;
    }

    public function get($len) {
        if ($len < 0) { $this->offset = strlen($this->buffer) - 1; return ""; }
        if ($len === true) return substr($this->buffer, $this->offset);
        $s = substr($this->buffer, $this->offset, $len);
        $this->offset += $len;
        return $s;
    }
    public function put($v) { $this->buffer .= $v; }
    public function feof() { return !isset($this->buffer[$this->offset]); }

    private function le() { return $this->endianness === self::LITTLE_ENDIAN; }
    public function getByte() { return ord($this->get(1)); }
    public function putByte($v) { $this->buffer .= chr($v & 0xff); }
    public function getShort() { $v = unpack($this->le() ? "v" : "n", $this->get(2))[1]; return $v >= 0x8000 ? $v - 0x10000 : $v; }
    public function putShort($v) { $this->buffer .= pack($this->le() ? "v" : "n", $v & 0xffff); }
    public function getInt() { $v = unpack($this->le() ? "V" : "N", $this->get(4))[1]; return $v >= 0x80000000 ? $v - 0x100000000 : $v; }
    public function putInt($v) { $this->buffer .= pack($this->le() ? "V" : "N", $v & 0xffffffff); }
    public function getLong() { return unpack($this->le() ? "P" : "J", $this->get(8))[1]; }
    public function putLong($v) { $this->buffer .= pack($this->le() ? "P" : "J", (int) $v); }
    public function getFloat() { return unpack($this->le() ? "g" : "G", $this->get(4))[1]; }
    public function putFloat($v) { $this->buffer .= pack($this->le() ? "g" : "G", (float) $v); }
    public function getDouble() { return unpack($this->le() ? "e" : "E", $this->get(8))[1]; }
    public function putDouble($v) { $this->buffer .= pack($this->le() ? "e" : "E", (float) $v); }
    public function getString() { $len = unpack($this->le() ? "v" : "n", $this->get(2))[1]; return $this->get($len); }
    public function putString($v) { $v = (string) $v; $this->buffer .= pack($this->le() ? "v" : "n", strlen($v)) . $v; }

    public function readTag() {
        $type = $this->getByte();
        $tag = self::createTag($type);
        if ($tag === null) return new tag\End;
        if ($tag instanceof tag\NamedTag) {
            $tag->setName($this->getString());
            $tag->read($this);
        }
        return $tag;
    }
    public function writeTag(tag\Tag $tag) {
        $this->putByte($tag->getType());
        if ($tag instanceof tag\NamedTag) {
            $this->putString($tag->getName());
            $tag->write($this);
        }
    }

    public function read($buffer, $doMultiple = false) {
        $this->offset = 0;
        $this->buffer = (string) $buffer;
        $this->data = $this->readTag();
        if ($doMultiple && !$this->feof()) {
            $this->data = [$this->data];
            do { $this->data[] = $this->readTag(); } while (!$this->feof());
        }
        $this->buffer = "";
    }
    public function readCompressed($buffer, $compression = ZLIB_ENCODING_GZIP) { $this->read(zlib_decode($buffer)); }

    /** @return string|false */
    public function write() {
        $this->offset = 0;
        $this->buffer = "";
        if ($this->data instanceof tag\Compound) { $this->writeTag($this->data); return $this->buffer; }
        if (is_array($this->data)) { foreach ($this->data as $t) $this->writeTag($t); return $this->buffer; }
        return false;
    }
    public function writeCompressed($compression = ZLIB_ENCODING_GZIP, $level = 7) {
        $d = $this->write();
        return $d === false ? false : zlib_encode($d, $compression, $level);
    }

    public function getData() { return $this->data; }
    public function setData($data) { $this->data = $data; }
    public function getArray() { return $this->data instanceof tag\Tag ? self::toArray($this->data) : []; }
    private static function toArray($tag) {
        $out = [];
        foreach ($tag->getValue() as $k => $v) $out[$k] = ($v instanceof tag\Compound || $v instanceof tag\Enum) ? self::toArray($v) : $v->getValue();
        return $out;
    }
}
