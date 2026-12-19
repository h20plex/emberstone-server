<?php
namespace pocketmine\permission;

use pocketmine\plugin\Plugin;

/* A set of permissions one plugin gives (or takes away from) one player. Removing it takes them all back. */
class PermissionAttachment {
    private $plugin;
    private $permissible;
    private $permissions = [];
    private $removed = null;

    public function __construct(Plugin $plugin, $permissible) {
        $this->plugin = $plugin;
        $this->permissible = $permissible;
    }
    public function getPlugin() { return $this->plugin; }
    public function getPermissible() { return $this->permissible; }
    public function setRemovalCallback($callback) { $this->removed = $callback; }
    public function getRemovalCallback() { return $this->removed; }
    public function getPermissions() { return $this->permissions; }
    public function clearPermissions() { $this->permissions = []; $this->changed(); }

    public function setPermission($name, $value) {
        $this->permissions[$name instanceof Permission ? $name->getName() : (string) $name] = (bool) $value;
        $this->changed();
    }
    public function setPermissions(array $permissions) {
        foreach ($permissions as $name => $value) $this->permissions[$name instanceof Permission ? $name->getName() : (string) $name] = (bool) $value;
        $this->changed();
    }
    public function unsetPermission($name) {
        unset($this->permissions[$name instanceof Permission ? $name->getName() : (string) $name]);
        $this->changed();
    }
    public function unsetPermissions(array $names) {
        foreach ($names as $name) unset($this->permissions[$name instanceof Permission ? $name->getName() : (string) $name]);
        $this->changed();
    }
    /* as PocketMine: the player's permissions are worked out again */
    private function changed() {
        if ($this->permissible !== null && method_exists($this->permissible, 'recalculatePermissions')) $this->permissible->recalculatePermissions();
    }
    public function remove() {
        if ($this->permissible !== null) $this->permissible->removeAttachment($this);
    }
}
