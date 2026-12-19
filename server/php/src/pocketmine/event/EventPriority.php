<?php
namespace pocketmine\event;

abstract class EventPriority {
    const LOWEST = 5;
    const LOW = 4;
    const NORMAL = 3;
    const HIGH = 2;
    const HIGHEST = 1;
    const MONITOR = 0;
}
