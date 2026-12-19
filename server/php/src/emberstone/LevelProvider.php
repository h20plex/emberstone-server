<?php
namespace emberstone;

use pocketmine\level\generator\Generator;
use pocketmine\level\Level;

/* What a world is stored as: its folder, seed and generator (Level::getProvider()). The chunks themselves
   are the game's own files. */
class LevelProvider {
    private array $gen = [];

    public function __construct(private Level $level) {
        $file = $level->getServer()->getDataPath() . 'worlds/' . $level->getFolderName() . '/generator.txt';
        if (is_file($file)) foreach (file($file, FILE_IGNORE_NEW_LINES) as $line)
            if (preg_match('/^(\w+)=(.*)$/', $line, $m)) $this->gen[$m[1]] = $m[2];
    }

    public function getLevel() { return $this->level; }
    public function getName() { return $this->level->getName(); }
    public function getPath() { return $this->level->getServer()->getDataPath() . 'worlds/' . $this->level->getFolderName() . '/'; }
    public function getSeed() { return $this->level->getSeed(); }
    public function getTime() { return $this->level->getTime(); }
    public function getSpawn() { return $this->level->getSpawnLocation(); }
    public function setSpawn($pos) { $this->level->setSpawnLocation($pos); }

    /** the generator's registered name: "myplot", "void", "normal" */
    public function getGenerator() {
        $kind = $this->gen['kind'] ?? '';
        if ($kind === 'void') return 'void';
        if ($kind === 'plugin') {
            $name = Generator::getGeneratorName('\\' . ltrim($this->gen['class'] ?? '', '\\'));
            return $name !== 'unknown' ? $name : Generator::getGeneratorName(ltrim($this->gen['class'] ?? '', '\\'));
        }
        return 'normal';
    }
    public function getGeneratorOptions() {
        $o = json_decode($this->gen['options'] ?? '', true);
        return is_array($o) ? $o : [];
    }
    public function saveChunks() {}
    public function saveLevelData() {}
    public function close() {}
}
