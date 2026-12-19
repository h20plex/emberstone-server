<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;

/* Emberstone does not fire this event yet; it exists so plugins that use it load. */
class PlayerBucketEmptyEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $blockClicked;
    protected $blockFace;
    protected $bucket;
    protected $item;
    public function __construct(...$args) {
        $this->player = $args[0] ?? null;
        $this->blockClicked = $args[1] ?? null;
        $this->blockFace = $args[2] ?? null;
        $this->bucket = $args[3] ?? null;
        $this->item = $args[4] ?? null;
    }
    public function getBlockClicked() { return $this->blockClicked; }
    public function setBlockClicked($value) { $this->blockClicked = $value; }
    public function getBlockFace() { return $this->blockFace; }
    public function setBlockFace($value) { $this->blockFace = $value; }
    public function getBucket() { return $this->bucket; }
    public function setBucket($value) { $this->bucket = $value; }
    public function getItem() { return $this->item; }
    public function setItem($value) { $this->item = $value; }
}
