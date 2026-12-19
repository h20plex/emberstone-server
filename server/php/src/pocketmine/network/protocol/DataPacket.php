<?php
namespace pocketmine\network\protocol;

use pocketmine\utils\Binary;

/*
 * A game message, built byte for byte like PocketMine 1.5 (MCPE 0.11):
 * big-endian numbers, strings as a 2-byte length + bytes, entity data
 * little-endian (Binary::writeMetadata). The server sends the bytes as they are.
 */
abstract class DataPacket extends \stdClass {
    const NETWORK_ID = 0;

    public $offset = 0;
    public $buffer = "";
    public $isEncoded = false;
    public $channel = 0;
    /** set by packets Emberstone can't build yet */
    public $ncUnsupported = false;

    public function pid() { return static::NETWORK_ID; }
    public function setChannel($channel) { $this->channel = (int) $channel; return $this; }
    public function getChannel() { return $this->channel; }
    public function getName() { return (new \ReflectionClass($this))->getShortName(); }

    abstract public function encode();
    public function decode() {}

    protected function reset() { $this->buffer = chr(static::NETWORK_ID); $this->offset = 0; }
    public function setBuffer($buffer = null, $offset = 0) { $this->buffer = (string) $buffer; $this->offset = (int) $offset; }
    public function getBuffer() { return $this->buffer; }
    public function getOffset() { return $this->offset; }
    public function feof() { return !isset($this->buffer[$this->offset]); }
    public function clean() { $this->buffer = null; $this->isEncoded = false; $this->offset = 0; return $this; }

    protected function get($len) {
        if ($len === true) { $s = substr($this->buffer, $this->offset); $this->offset = strlen($this->buffer); return $s; }
        $s = substr($this->buffer, $this->offset, $len); $this->offset += $len; return $s;
    }
    protected function put($str) { $this->buffer .= $str; }
    protected function getByte() { return ord($this->get(1)); }
    protected function putByte($v) { $this->buffer .= chr($v & 0xff); }
    protected function getShort($signed = true) { return $signed ? Binary::readSignedShort($this->get(2)) : Binary::readShort($this->get(2)); }
    protected function putShort($v) { $this->buffer .= Binary::writeShort($v); }
    protected function getInt() { return Binary::readInt($this->get(4)); }
    protected function putInt($v) { $this->buffer .= Binary::writeInt($v); }
    protected function getLong() { return Binary::readLong($this->get(8)); }
    protected function putLong($v) { $this->buffer .= Binary::writeLong($v); }
    protected function getFloat() { return Binary::readFloat($this->get(4)); }
    protected function putFloat($v) { $this->buffer .= Binary::writeFloat($v); }
    protected function getString() { return $this->get($this->getShort(false)); }
    protected function putString($v) { $this->putShort(strlen((string) $v)); $this->buffer .= $v; }
    protected function getTriad() { return Binary::readTriad($this->get(3)); }
    protected function putTriad($v) { $this->buffer .= Binary::writeTriad($v); }
    protected function putSlot($item) {
        if ($item === null) { $this->putShort(0); $this->putByte(0); $this->putShort(0); return; }
        $this->putShort($item->getId()); $this->putByte($item->getCount()); $this->putShort($item->getDamage());
    }
}
