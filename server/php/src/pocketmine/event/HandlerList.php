<?php
namespace pocketmine\event;

/* Kept for plugins that touch it; Emberstone's PluginManager does the work. */
class HandlerList {
    private static $lists = [];
    public static function getHandlerListFor($event) { return self::$lists[$event] ??= new HandlerList(); }
    public static function unregisterAll($object = null) { \pocketmine\Server::getInstance()->getPluginManager()->unregisterAll($object); }
    public function unregister($object) { \pocketmine\Server::getInstance()->getPluginManager()->unregisterAll($object); }
    public function getRegisteredListeners($priority = null) { return []; }
    public static function getHandlerLists() { return array_values(self::$lists); }
}
