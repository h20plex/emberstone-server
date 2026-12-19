<?php
namespace pocketmine\level\generator\biome;

/* Biome numbers (Minecraft's) and their grass colour. */
class Biome {
    const OCEAN = 0;
    const PLAINS = 1;
    const DESERT = 2;
    const MOUNTAINS = 3;
    const FOREST = 4;
    const TAIGA = 5;
    const SWAMP = 6;
    const RIVER = 7;
    const HELL = 8;
    const ICE_PLAINS = 12;
    const SMALL_MOUNTAINS = 20;
    const BIRCH_FOREST = 27;
    const MAX_BIOMES = 256;

    private static $info = [
        self::OCEAN => ["Ocean", 0x8eb971], self::PLAINS => ["Plains", 0x91bd59], self::DESERT => ["Desert", 0xbfb755],
        self::MOUNTAINS => ["Mountains", 0x8ab689], self::FOREST => ["Forest", 0x79c05a], self::TAIGA => ["Taiga", 0x86b783],
        self::SWAMP => ["Swamp", 0x6a7039], self::RIVER => ["River", 0x8eb971], self::HELL => ["Hell", 0xbfb755],
        self::ICE_PLAINS => ["Ice Plains", 0x80b497], self::SMALL_MOUNTAINS => ["Small Mountains", 0x8ab689],
        self::BIRCH_FOREST => ["Birch Forest", 0x88bb67],
    ];
    private static $made = [];
    protected $id;

    protected function __construct($id) { $this->id = (int) $id; }
    public static function init() {}
    public static function getBiome($id) {
        $id = isset(self::$info[(int) $id]) ? (int) $id : self::OCEAN;
        return self::$made[$id] ??= new Biome($id);
    }
    public function getId() { return $this->id; }
    public function getName() { return self::$info[$this->id][0]; }
    public function getColor() { return self::$info[$this->id][1]; }
}
