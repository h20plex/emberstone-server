<?php
namespace pocketmine\event\inventory;

use pocketmine\event\Cancellable;
use pocketmine\event\Event;

/*
 * Fired when a player moves items out of their inventory. Emberstone fires it
 * for dropping an item. The transaction answers both PocketMine 1.5's
 * getTransactions() and later versions' getActions().
 */
class InventoryTransactionEvent extends Event implements Cancellable {
    public static $handlerList = null;
    private $transaction;

    public function __construct($transaction) { $this->transaction = $transaction; }
    public function getTransaction() { return $this->transaction; }
}
