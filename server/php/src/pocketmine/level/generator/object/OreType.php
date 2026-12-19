<?php
namespace pocketmine\level\generator\object;

/* What an ore populator places: a block, how many clusters per chunk, how big, between which heights. */
class OreType {
    public $material;
    public $clusterCount;
    public $clusterSize;
    public $minHeight;
    public $maxHeight;

    public function __construct($material, $clusterCount, $clusterSize, $minHeight, $maxHeight) {
        $this->material = $material;
        $this->clusterCount = (int) $clusterCount;
        $this->clusterSize = (int) $clusterSize;
        $this->minHeight = (int) $minHeight;
        $this->maxHeight = (int) $maxHeight;
    }
}
