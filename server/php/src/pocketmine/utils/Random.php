<?php
namespace pocketmine\utils;

/* Seeded random numbers (xorshift128): the same seed gives the same numbers, which world generators rely on. */
class Random {
    protected $seed;
    private $x, $y, $z, $w;

    public function __construct($seed = -1) {
        if ($seed === -1) $seed = time();
        $this->setSeed($seed);
    }
    public function setSeed($seed) {
        $this->seed = (int) $seed;
        $this->x = 123456789 ^ $this->seed;
        $this->y = 362436069 ^ (($this->seed << 17) | (($this->seed >> 15) & 0x7fffffff)) & 0xffffffff;
        $this->z = 521288629 ^ (($this->seed << 31) | (($this->seed >> 3) & 0x7fffffff)) & 0xffffffff;
        $this->w = 88675123 ^ (($this->seed << 18) | (($this->seed >> 14) & 0x7fffffff)) & 0xffffffff;
    }
    public function getSeed() { return $this->seed; }

    /** 0 .. 2147483647 */
    public function nextInt() { return $this->nextSignedInt() & 0x7fffffff; }
    /** -2147483648 .. 2147483647 */
    public function nextSignedInt() {
        $t = ($this->x ^ ($this->x << 11)) & 0xffffffff;
        $this->x = $this->y; $this->y = $this->z; $this->z = $this->w;
        $this->w = ($this->w ^ (($this->w >> 19) & 0x7fffffff) ^ ($t ^ (($t >> 8) & 0x7fffffff))) & 0xffffffff;
        return $this->w >= 0x80000000 ? $this->w - 0x100000000 : $this->w;
    }
    /** 0 .. 1 */
    public function nextFloat() { return $this->nextInt() / 0x7fffffff; }
    /** -1 .. 1 */
    public function nextSignedFloat() { return $this->nextSignedInt() / 0x7fffffff; }
    public function nextBoolean() { return ($this->nextSignedInt() & 0x01) === 0; }
    /** $start .. $end, both included */
    public function nextRange($start = 0, $end = 0x7fffffff) { return $start + ($this->nextInt() % ($end + 1 - $start)); }
    /** 0 .. $bound - 1 */
    public function nextBoundedInt($bound) { return $this->nextInt() % max(1, (int) $bound); }
}
