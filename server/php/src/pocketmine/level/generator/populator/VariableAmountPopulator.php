<?php
namespace pocketmine\level\generator\populator;

use pocketmine\utils\Random;

/* A populator that puts `base` + up to `random` of something in each chunk. */
abstract class VariableAmountPopulator extends Populator {
    protected $baseAmount = 0;
    protected $randomAmount = 0;
    public function setBaseAmount($amount) { $this->baseAmount = (int) $amount; }
    public function setRandomAmount($amount) { $this->randomAmount = (int) $amount; }
    public function getBaseAmount() { return $this->baseAmount; }
    public function getRandomAmount() { return $this->randomAmount; }
    public function getAmount(Random $random) { return $this->baseAmount + ($this->randomAmount > 0 ? $random->nextRange(0, $this->randomAmount) : 0); }

    /** the top block a plant could stand on (grass or dirt), or -1 */
    protected static function groundAt($level, $x, $z, array $ground = [2, 3]) {
        for ($y = 127; $y > 0; --$y) {
            $id = $level->getBlockIdAt($x, $y, $z);
            if ($id === 0 || $id === 18 || $id === 161 || $id === 31 || $id === 78) continue;
            return in_array($id, $ground, true) ? $y : -1;
        }
        return -1;
    }
}
