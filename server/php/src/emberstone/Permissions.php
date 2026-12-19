<?php
namespace emberstone;

use pocketmine\permission\Permission;
use pocketmine\plugin\PluginManager;

/*
 * The server's permission names (emberstone.command.<command> and a few more), so plugins can give them
 * to players or take them away. Plugins written for PocketMine use PocketMine's names for the same
 * commands (pocketmine.command.kick...): those are registered here too, each with the server's name
 * under it, so giving one gives the other. The server itself only knows its own names.
 */
final class Permissions {
    /** @var array<string,bool> the server's own names */
    private static array $server = [];

    /* PocketMine's name => the server's command(s) it covers; group names (pocketmine.command.time) are made below */
    private const POCKETMINE = [
        'pocketmine.command.version' => ['version'], 'pocketmine.command.plugins' => ['plugins'],
        'pocketmine.command.seed' => ['seed'], 'pocketmine.command.help' => ['help'], 'pocketmine.command.stop' => ['stop'],
        'pocketmine.command.tell' => ['tell'], 'pocketmine.command.defaultgamemode' => ['defaultgamemode'],
        'pocketmine.command.ban.player' => ['ban'], 'pocketmine.command.ban.list' => ['banlist'],
        'pocketmine.command.unban.player' => ['pardon'], 'pocketmine.command.say' => ['say'], 'pocketmine.command.me' => ['me'],
        'pocketmine.command.list' => ['list'], 'pocketmine.command.difficulty' => ['difficulty'],
        'pocketmine.command.kick' => ['kick'], 'pocketmine.command.op.give' => ['op'], 'pocketmine.command.op.take' => ['deop'],
        'pocketmine.command.whitelist.add' => ['whitelist'], 'pocketmine.command.whitelist.remove' => ['whitelist'],
        'pocketmine.command.whitelist.reload' => ['whitelist'], 'pocketmine.command.whitelist.enable' => ['whitelist'],
        'pocketmine.command.whitelist.disable' => ['whitelist'], 'pocketmine.command.whitelist.list' => ['whitelist'],
        'pocketmine.command.give' => ['give'], 'pocketmine.command.effect' => ['effect'],
        'pocketmine.command.gamemode' => ['gamemode', 'gmc', 'gms'],
        'pocketmine.command.kill.self' => ['kill'], 'pocketmine.command.kill.other' => ['kill.other'],
        'pocketmine.command.spawnpoint' => ['spawnpoint'], 'pocketmine.command.setworldspawn' => ['setworldspawn'],
        'pocketmine.command.teleport' => ['tp'],
        'pocketmine.command.time.add' => ['time'], 'pocketmine.command.time.set' => ['time', 'day'],
        'pocketmine.command.time.start' => ['time'], 'pocketmine.command.time.stop' => ['time'],
        'pocketmine.command.time.query' => ['time'],
        'pocketmine.command.timings' => ['timings'], 'pocketmine.command.reload' => ['reload'],
        'pocketmine.command.status' => ['status'],
    ];

    public static function register(PluginManager $pm): void {
        self::$server = [];
        $f = Bridge::ask('permnodes');
        $defaults = [];
        for ($i = 0; $i + 1 < count($f); $i += 2) {
            self::$server[$f[$i]] = true;
            $defaults[$f[$i]] = $f[$i + 1] === 'true' ? Permission::DEFAULT_TRUE : Permission::DEFAULT_OP;
            $pm->addPermission(new Permission($f[$i], "The server's " . self::describe($f[$i]), $defaults[$f[$i]]));
        }
        $commands = array_filter(array_keys(self::$server), fn($n) => strpos($n, 'emberstone.command.') === 0);
        $pm->addPermission(new Permission('emberstone.command', "All of the server's commands", Permission::DEFAULT_OP,
            array_fill_keys($commands, true)));
        $pm->addPermission(new Permission('emberstone', 'Everything of the server', Permission::DEFAULT_OP,
            array_fill_keys(array_merge(['emberstone.command'], array_diff(array_keys(self::$server), $commands)), true)));

        /* PocketMine's names */
        $groups = [];
        foreach (self::POCKETMINE as $name => $cmds) {
            $children = [];
            $default = Permission::DEFAULT_OP;
            foreach ($cmds as $c) {
                if (!isset(self::$server["emberstone.command.$c"])) continue;
                $children["emberstone.command.$c"] = true;
                if ($defaults["emberstone.command.$c"] === Permission::DEFAULT_TRUE) $default = Permission::DEFAULT_TRUE;
            }
            if (!$children) continue;
            $pm->addPermission(new Permission($name, 'Same as ' . implode(', ', array_keys($children)), $default, $children));
            /* pocketmine.command.time.set is under pocketmine.command.time, which is under pocketmine.command */
            $parts = explode('.', $name);
            for ($n = count($parts) - 1; $n >= 2; $n--) {
                $parent = implode('.', array_slice($parts, 0, $n));
                $child = implode('.', array_slice($parts, 0, $n + 1));
                $groups[$parent][$child] = true;
            }
        }
        $groups['pocketmine']['pocketmine.command'] = true;
        foreach ($groups as $parent => $children)
            $pm->addPermission(new Permission($parent, 'A group of permissions', Permission::DEFAULT_OP, $children));
    }

    /** is it one of the server's own names (the ones the server checks)? */
    public static function isServer(string $node): bool { return isset(self::$server[$node]); }

    private static function describe(string $node): string {
        if ($node === 'emberstone.command.kill.other') return '/kill on other players';
        if ($node === 'emberstone.spawnprotect.bypass') return 'building in the spawn area';
        return strpos($node, 'emberstone.command.') === 0 ? '/' . substr($node, strlen('emberstone.command.')) : $node;
    }
}
