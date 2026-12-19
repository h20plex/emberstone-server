<?php
namespace pocketmine\entity;

use pocketmine\Player;

/* Potion effects (PocketMine 1.5). Emberstone gives them with the game's own effects. */
class Effect {
    const SPEED = 1;
    const SLOWNESS = 2;
    const HASTE = 3;
    const SWIFTNESS = 3;
    const FATIGUE = 4;
    const MINING_FATIGUE = 4;
    const STRENGTH = 5;
    const JUMP = 8;
    const NAUSEA = 9;
    const CONFUSION = 9;
    const REGENERATION = 10;
    const DAMAGE_RESISTANCE = 11;
    const FIRE_RESISTANCE = 12;
    const WATER_BREATHING = 13;
    const INVISIBILITY = 14;
    const WEAKNESS = 18;
    const POISON = 19;
    const WITHER = 20;

    private static $names = [1 => "speed", 2 => "slowness", 3 => "haste", 4 => "mining_fatigue", 5 => "strength", 8 => "jump",
        9 => "nausea", 10 => "regeneration", 11 => "damage_resistance", 12 => "fire_resistance", 13 => "water_breathing",
        14 => "invisibility", 18 => "weakness", 19 => "poison", 20 => "wither"];

    protected $id;
    protected $name;
    protected $duration = 600;
    protected $amplifier = 0;
    protected $show = true;
    protected $ambient = false;
    protected $bad = false;

    public static function init() {}

    public static function getEffect($id) {
        $id = (int) $id;
        return isset(self::$names[$id]) ? new Effect($id, self::$names[$id]) : null;
    }
    public static function getEffectByName($name) {
        $id = array_search(strtolower((string) $name), self::$names, true);
        return $id === false ? null : new Effect($id, self::$names[$id]);
    }

    public function __construct($id, $name, $r = 0, $g = 0, $b = 0, $isBad = false) {
        $this->id = (int) $id;
        $this->name = (string) $name;
        $this->bad = (bool) $isBad;
    }

    public function getId() { return $this->id; }
    public function getName() { return $this->name; }
    public function getDuration() { return $this->duration; }
    public function setDuration($ticks) { $this->duration = (int) $ticks; return $this; }
    public function getAmplifier() { return $this->amplifier; }
    public function setAmplifier($amplifier) { $this->amplifier = (int) $amplifier & 0xff; return $this; }
    public function isVisible() { return $this->show; }
    public function setVisible($bool) { $this->show = (bool) $bool; return $this; }
    public function isAmbient() { return $this->ambient; }
    public function setAmbient($ambient = true) { $this->ambient = (bool) $ambient; return $this; }
    public function isBad() { return $this->bad; }
    public function canTick() { return false; }
    public function applyEffect($entity) {}
    public function add($entity, $modify = false) { if ($entity instanceof Player) $entity->addEffect($this); }
    public function remove($entity) { if ($entity instanceof Player) $entity->removeEffect($this->id); }
}
