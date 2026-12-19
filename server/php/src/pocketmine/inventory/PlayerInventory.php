<?php
namespace pocketmine\inventory;

use emberstone\Bridge;
use pocketmine\item\Item;
use pocketmine\Player;

/*
 * A player's inventory, like PocketMine 1.5: slots 0-35, then the 4 armor
 * slots as 36-39 (helmet, chestplate, leggings, boots). The hotbar shows
 * slots 0-8. Read live from the game; changes are sent to the player when
 * the plugin is done.
 */
class PlayerInventory extends BaseInventory {
    use \emberstone\Unsupported;

    private Player $holder;

    public function __construct(Player $holder) { $this->holder = $holder; }

    public function getHolder() { return $this->holder; }
    public function getSize() { return 36; }
    public function getHotbarSize() { return 9; }
    public function getMaxStackSize() { return 64; }
    public function getName() { return "Player"; }
    public function getTitle() { return "Player"; }
    public function getViewers() { return [$this->holder]; }

    private function who() { return $this->holder->getName(); }

    private static function item(array $r) {
        $id = (int) ($r[0] ?? 0);
        return $id > 0 ? Item::get($id, (int) ($r[2] ?? 0), (int) ($r[1] ?? 1)) : Item::get(Item::AIR, 0, 0);
    }

    public function getItem($index) {
        $index = (int) $index;
        if ($index >= 36 && $index < 40) return $this->getArmorItem($index - 36);
        return self::item(Bridge::ask('slot', $this->who(), $index));
    }

    public function setItem($index, Item $item, $send = true) {
        $index = (int) $index;
        if ($index >= 36 && $index < 40) return $this->setArmorItem($index - 36, $item);
        if ($index < 0 || $index >= 36) return false;
        Bridge::act('slot', $this->who(), $index, $item->getId(), $item->getId() ? max(0, $item->getCount()) : 0, (int) $item->getDamage());
        return true;
    }

    public function clear($index, $send = true) { return $this->setItem($index, Item::get(Item::AIR, 0, 0)); }
    public function clearAll() { Bridge::act('clear', $this->who()); }

    /** slot => Item, empty slots left out (as PocketMine) */
    public function getContents() {
        $out = [];
        foreach (Bridge::ask('inv', $this->who()) as $i => $s) {
            if ($i >= 36) break;
            $item = self::item(explode(':', $s));
            if ($item->getId() !== 0) $out[$i] = $item;
        }
        return $out;
    }

    public function setContents(array $items, $send = true) {
        for ($i = 0; $i < 36; $i++) $this->setItem($i, $items[$i] ?? Item::get(Item::AIR, 0, 0));
    }

    public function getItemInHand() { return self::item(Bridge::ask('hand', $this->who())); }
    public function setItemInHand(Item $item) { return $this->setItem($this->getHeldItemIndex(), $item); }
    /* hotbar place i holds inventory slot i (Emberstone links them that way, like PocketMine's default) */
    public function getHeldItemIndex() { return (int) (Bridge::ask('held', $this->who())[0] ?? 0); }
    public function getHeldItemSlot() { return $this->getHeldItemIndex(); }
    public function setHeldItemIndex($index) {
        $index = (int) $index;
        if ($index < 0 || $index >= 9) return;
        Bridge::act('select', $this->who(), $index);
        $item = $this->getItem($index);
        $pk = new \pocketmine\network\protocol\PlayerEquipmentPacket();   /* tells their game to hold that place */
        $pk->eid = $this->holder->getId();
        $pk->item = $item->getId();
        $pk->meta = $item->getDamage();
        $pk->slot = $index + 9;
        $pk->selectedSlot = $index;
        $this->holder->dataPacket($pk);
    }

    public function addItem(...$slots) {
        foreach ($slots as $item) {
            if ($item instanceof Item && $item->getId() !== 0 && $item->getCount() > 0)
                Bridge::act('give', $this->who(), $item->getId(), (int) $item->getDamage(), $item->getCount());
        }
        return [];
    }
    public function canAddItem(Item $item) { return $this->firstEmpty() !== -1 || $this->first($item) !== -1; }

    public function contains(Item $item) {
        $need = max(1, $item->getCount());
        foreach ($this->getContents() as $i) if ($i->getId() === $item->getId() && ($item->getDamage() === null || $i->getDamage() === $item->getDamage())) $need -= $i->getCount();
        return $need <= 0;
    }
    public function all(Item $item) {
        return array_filter($this->getContents(), fn($i) => $i->getId() === $item->getId() && $i->getDamage() === $item->getDamage());
    }
    public function first(Item $item) {
        foreach ($this->getContents() as $slot => $i) if ($i->getId() === $item->getId() && $i->getDamage() === $item->getDamage()) return $slot;
        return -1;
    }
    public function firstEmpty() {
        $have = $this->getContents();
        for ($i = 0; $i < 36; $i++) if (!isset($have[$i])) return $i;
        return -1;
    }
    public function remove(Item $item) { foreach (array_keys($this->all($item)) as $slot) $this->clear($slot); }
    public function removeItem(...$slots) {
        $left = [];
        foreach ($slots as $item) {
            $n = $item->getCount();
            foreach ($this->getContents() as $slot => $i) {
                if ($n <= 0) break;
                if ($i->getId() !== $item->getId() || $i->getDamage() !== $item->getDamage()) continue;
                $take = min($n, $i->getCount());
                $i->setCount($i->getCount() - $take);
                $this->setItem($slot, $i->getCount() > 0 ? $i : Item::get(Item::AIR, 0, 0));
                $n -= $take;
            }
            if ($n > 0) { $l = clone $item; $l->setCount($n); $left[] = $l; }
        }
        return $left;
    }

    /* ---- armor: 0 helmet, 1 chestplate, 2 leggings, 3 boots ---- */
    public function getArmorItem($index) {
        $s = Bridge::ask('inv', $this->who())[36 + (int) $index] ?? '0:0:0';
        return self::item(explode(':', $s));
    }
    public function setArmorItem($index, Item $item) {
        Bridge::act('armor', $this->who(), (int) $index, $item->getId(), (int) $item->getDamage());
        return true;
    }
    public function getArmorContents() { $a = []; for ($i = 0; $i < 4; $i++) $a[$i] = $this->getArmorItem($i); return $a; }
    public function setArmorContents(array $items) { for ($i = 0; $i < 4; $i++) $this->setArmorItem($i, $items[$i] ?? Item::get(Item::AIR, 0, 0)); }
    public function getHelmet() { return $this->getArmorItem(0); }
    public function getChestplate() { return $this->getArmorItem(1); }
    public function getLeggings() { return $this->getArmorItem(2); }
    public function getBoots() { return $this->getArmorItem(3); }
    public function setHelmet(Item $i) { return $this->setArmorItem(0, $i); }
    public function setChestplate(Item $i) { return $this->setArmorItem(1, $i); }
    public function setLeggings(Item $i) { return $this->setArmorItem(2, $i); }
    public function setBoots(Item $i) { return $this->setArmorItem(3, $i); }

    public function sendContents($target) { Bridge::act('sendinv', $this->who()); }
    public function sendArmorContents($target) { Bridge::act('sendinv', $this->who()); }
    public function sendSlot($index, $target) { Bridge::act('sendinv', $this->who()); }
}
