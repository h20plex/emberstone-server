<?php
namespace pocketmine\permission;

/* One permission a player ends up with, and where it came from. */
class PermissionAttachmentInfo {
    private $permissible, $permission, $attachment, $value;
    public function __construct($permissible, $permission, $attachment, $value) {
        $this->permissible = $permissible; $this->permission = $permission;
        $this->attachment = $attachment; $this->value = (bool) $value;
    }
    public function getPermissible() { return $this->permissible; }
    public function getPermission() { return $this->permission; }
    public function getAttachment() { return $this->attachment; }
    public function getValue() { return $this->value; }
}
