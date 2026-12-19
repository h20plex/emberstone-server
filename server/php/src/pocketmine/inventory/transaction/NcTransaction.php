<?php
namespace pocketmine\inventory\transaction;

use pocketmine\Player;

/* One player's item move, in the shapes PocketMine 1.5 (TransactionGroup) and 3 (InventoryTransaction) use. */
class NcTransaction {
    private $source;
    private $actions;

    public function __construct(Player $source, array $actions) { $this->source = $source; $this->actions = $actions; }
    public function getSource() { return $this->source; }
    public function getPlayer() { return $this->source; }
    public function getActions() { return $this->actions; }
    public function getTransactions() { return $this->actions; }
    public function getInventories() { return [$this->source->getInventory()]; }
    public function getCreationTime() { return microtime(true); }
    public function canExecute() { return true; }
    public function execute() { return true; }
}
