<?php
namespace pocketmine\permission;

interface Permissible extends ServerOperator {
    public function isPermissionSet($name);
    public function hasPermission($name);
}
