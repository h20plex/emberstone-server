<?php
/*
 * Emberstone Server: runs PocketMine-MP plugins (API 1.x, the MCPE 0.11 era).
 *
 * The server (src/plugin/pocketmine.c) starts this program and talks to it
 * over stdin/stdout, one message per line. src/pocketmine/ holds the
 * PocketMine classes plugins use; src/emberstone/ is the glue.
 */

error_reporting(E_ALL);
ini_set('display_errors', 'stderr');
date_default_timezone_set(@date_default_timezone_get() ?: 'UTC');

spl_autoload_register(function ($class) {
    $file = __DIR__ . '/src/' . str_replace('\\', '/', $class) . '.php';
    if (is_file($file)) require $file;
});
require __DIR__ . '/src/emberstone/functions.php';
/* plugins look for these among the loaded classes to know what the server has (PurePerms: UUIDs) */
class_exists(\pocketmine\utils\UUID::class);

if (($argv[1] ?? '') === '--nc-child') emberstone\Child::main((string) ($argv[2] ?? ''));   /* a helper (see Child.php) */
emberstone\Bridge::run();
