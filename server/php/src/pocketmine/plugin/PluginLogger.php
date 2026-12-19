<?php
namespace pocketmine\plugin;

use pocketmine\utils\MainLogger;

/* "[PluginName] message" in the server window. */
class PluginLogger extends MainLogger {
    public function __construct(Plugin $context) {
        $prefix = $context->getDescription()->getPrefix();
        parent::__construct("[" . ($prefix !== null && $prefix !== "" ? $prefix : $context->getName()) . "] ");
    }
}
