<?php
namespace pocketmine\plugin;

use emberstone\Bridge;
use pocketmine\command\Command;
use pocketmine\event\Cancellable;
use pocketmine\event\Event;
use pocketmine\event\EventPriority;
use pocketmine\event\Listener;
use pocketmine\event\plugin\PluginDisableEvent;
use pocketmine\event\plugin\PluginEnableEvent;
use pocketmine\permission\Permission;
use pocketmine\Server;

class PluginManager {
    use \emberstone\Unsupported;

    /** @var Plugin[] name => plugin */
    private $plugins = [];
    /** @var Permission[] */
    private $permissions = [];
    private $handlers = [];
    private $sorted = null;
    private $order = 0;

    /* commands everyone may use when a plugin asks for a "pocketmine.command.*" permission */
    private const EVERYONE_COMMANDS = ['help', 'list', 'me', 'tell', 'kill', 'version', 'plugins'];

    public function getPlugin($name) {
        if (isset($this->plugins[$name])) return $this->plugins[$name];
        foreach ($this->plugins as $k => $p) if (strcasecmp($k, $name) === 0) return $p;
        return null;
    }

    public function getPlugins() { return $this->plugins; }
    public function ncAdd(Plugin $plugin) { $this->plugins[$plugin->getDescription()->getName()] = $plugin; }
    public function isPluginEnabled(Plugin $plugin) { return isset($this->plugins[$plugin->getDescription()->getName()]) && $plugin->isEnabled(); }

    public function enablePlugin(Plugin $plugin) {
        if ($plugin->isEnabled()) return;
        try {
            $plugin->setEnabled(true);
            $this->callEvent(new PluginEnableEvent($plugin));
        } catch (\Throwable $e) {
            Bridge::log(3, "[PocketMine] Could not enable " . $plugin->getDescription()->getFullName() . ": " . Bridge::describe($e));
            $this->disablePlugin($plugin);
        }
    }

    public function disablePlugin(Plugin $plugin) {
        if ($plugin->isEnabled()) {
            try { $this->callEvent(new PluginDisableEvent($plugin)); } catch (\Throwable $e) {}
            try {
                $plugin->setEnabled(false);
            } catch (\Throwable $e) {
                Bridge::log(3, "[PocketMine] Error while disabling " . $plugin->getDescription()->getFullName() . ": " . Bridge::describe($e));
            }
        }
        Server::getInstance()->getScheduler()->cancelTasks($plugin);
        $this->unregisterAll($plugin);
    }

    public function enablePlugins($type = null) { foreach ($this->plugins as $p) $this->enablePlugin($p); }
    public function disablePlugins() { foreach (array_reverse($this->plugins) as $p) $this->disablePlugin($p); }
    public function clearPlugins() { $this->disablePlugins(); $this->plugins = []; $this->handlers = []; $this->sorted = null; $this->permissions = []; }

    /* ---- permissions ---- */
    public function getPermission($name) { return $this->permissions[$name] ?? null; }
    public function addPermission(Permission $permission) {
        if (isset($this->permissions[$permission->getName()])) return false;
        $this->permissions[$permission->getName()] = $permission;
        return true;
    }
    public function removePermission($permission) { unset($this->permissions[$permission instanceof Permission ? $permission->getName() : $permission]); }
    public function getPermissions() { return $this->permissions; }
    public function getDefaultPermissions($op) { return array_filter($this->permissions, fn($p) => $p->allows((bool) $op)); }
    public function recalculatePermissionDefaults(Permission $permission) {}
    public function subscribeToPermission($permission, $permissible) {}
    public function unsubscribeFromPermission($permission, $permissible) {}
    public function getPermissionSubscriptions($permission) { return []; }
    public function subscribeToDefaultPerms($op, $permissible) {}
    public function unsubscribeFromDefaultPerms($op, $permissible) {}
    public function getDefaultPermSubscriptions($op) { return []; }

    /** does a player (op or not) have this permission node by default? */
    public function allows(string $node, bool $op): bool {
        if (isset($this->permissions[$node])) return $this->permissions[$node]->allows($op);
        foreach ($this->permissions as $perm)   /* a parent permission that lists it as a child */
            if (isset($perm->getChildren()[$node]) && $perm->getChildren()[$node] === true && $perm->allows($op)) return true;
        if (strpos($node, 'pocketmine.command.') === 0) {
            $cmd = substr($node, 19);
            return $op || in_array($cmd, self::EVERYONE_COMMANDS, true) || strpos($cmd, 'tell') === 0;
        }
        if ($node === 'pocketmine.broadcast.user') return true;
        return $op;   /* unknown nodes: ops only, like PocketMine */
    }

    public function commandForEveryone(Command $command): bool {
        $perm = $command->getPermission();
        if ($perm === null || $perm === '') return true;
        foreach (explode(';', $perm) as $node) if ($this->allows($node, false)) return true;
        return false;
    }

    /* ---- events ---- */
    public function registerEvents(Listener $listener, Plugin $plugin) {
        if (!$plugin->isEnabled()) throw new PluginException("Plugin attempted to register " . get_class($listener) . " while not enabled");
        $reflection = new \ReflectionClass(get_class($listener));
        foreach ($reflection->getMethods(\ReflectionMethod::IS_PUBLIC) as $method) {
            if ($method->isStatic() || $method->isConstructor() || $method->isAbstract()) continue;
            $params = $method->getParameters();
            if (count($params) < 1 || $method->getNumberOfRequiredParameters() > 1) continue;
            $type = $params[0]->getType();
            if (!($type instanceof \ReflectionNamedType) || $type->isBuiltin()) continue;
            $class = $type->getName();
            if (!class_exists($class) || !is_a($class, Event::class, true)) continue;
            $doc = (string) $method->getDocComment();
            if (stripos($doc, '@notHandler') !== false) continue;
            $priority = EventPriority::NORMAL;
            if (preg_match('/^[\t ]*\*[\t ]*@priority[\t ]+([a-zA-Z]+)/m', $doc, $m) && defined(EventPriority::class . '::' . strtoupper($m[1])))
                $priority = constant(EventPriority::class . '::' . strtoupper($m[1]));
            $ignoreCancelled = (bool) preg_match('/^[\t ]*\*[\t ]*@ignoreCancelled[\t ]+(true|1|yes)/mi', $doc);
            $this->registerEvent($class, $listener, $priority, new MethodEventExecutor($method->getName()), $plugin, $ignoreCancelled);
        }
    }

    public function registerEvent($event, Listener $listener, $priority, EventExecutor $executor, Plugin $plugin, $ignoreCancelled = false) {
        if (!is_a($event, Event::class, true)) throw new PluginException($event . " is not an Event");
        if (!$plugin->isEnabled()) throw new PluginException("Plugin attempted to register " . $event . " while not enabled");
        $this->handlers[] = ['event' => $event, 'priority' => (int) $priority, 'order' => $this->order++, 'listener' => $listener,
            'executor' => $executor, 'plugin' => $plugin, 'ignoreCancelled' => (bool) $ignoreCancelled];
        $this->sorted = null;
        /* these come often: the server only sends them when someone listens */
        foreach (['pocketmine\\event\\player\\PlayerMoveEvent' => 'move', 'pocketmine\\event\\player\\PlayerRespawnEvent' => 'respawn',
                  'pocketmine\\event\\server\\DataPacketReceiveEvent' => 'packet',
                  'pocketmine\\event\\block\\BlockUpdateEvent' => 'blockupdate'] as $class => $key)
            if (is_a($class, $event, true)) \emberstone\Bridge::act('listen', $key);
    }

    public function unregisterAll($object = null) {
        if ($object === null) { $this->handlers = []; }
        else $this->handlers = array_values(array_filter($this->handlers, fn($h) => $h['plugin'] !== $object && $h['listener'] !== $object));
        $this->sorted = null;
    }

    public function callEvent(Event $event) {
        if ($this->sorted === null) {
            $this->sorted = $this->handlers;
            /* LOWEST runs first, MONITOR last; same priority: in the order registered */
            usort($this->sorted, fn($a, $b) => [$b['priority'], $a['order']] <=> [$a['priority'], $b['order']]);
        }
        foreach ($this->sorted as $h) {
            if (!($event instanceof $h['event']) || !$h['plugin']->isEnabled()) continue;
            if ($h['ignoreCancelled'] && $event instanceof Cancellable && $event->isCancelled()) continue;
            try {
                $h['executor']->execute($h['listener'], $event);
            } catch (\Throwable $e) {
                Bridge::log(3, "[PocketMine] Could not pass " . $event->getEventName() . " to " . $h['plugin']->getDescription()->getFullName() . ": " . Bridge::describe($e));
            }
        }
    }
}
