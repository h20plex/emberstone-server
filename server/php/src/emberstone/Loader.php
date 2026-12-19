<?php
/*
 * Finds and loads PocketMine plugins in plugins/: .phar files, and folders
 * with a plugin.yml (src/ inside, like PocketMine's DevTools folder plugins).
 *
 * Each plugin is first test-loaded in a helper process (a copy made with fork on
 * Linux, a fresh PHP on Windows: see Child.php). Old plugins sometimes don't fit
 * today's PHP, and that kind of mistake stops PHP outright; in the helper it only
 * stops the helper, and the plugin is skipped with the reason instead of turning
 * every plugin off.
 */
namespace emberstone;

use pocketmine\command\PluginCommand;
use pocketmine\plugin\PluginBase;
use pocketmine\plugin\PluginDescription;
use pocketmine\Server;

final class Loader {
    /** plugins whose classes can be loaded: [base, blocked files] (a fresh helper process sets up the same) */
    private static array $bases = [];

    public static function loadAll(Server $server, string $dir): void {
        Compat::setCacheDir(dirname(rtrim($dir, '/')) . '/.engine/php-compat');
        $found = [];
        foreach (@scandir($dir) ?: [] as $entry) {
            if ($entry[0] === '.') continue;
            $path = $dir . $entry;
            if (is_file($path) && strtolower(substr($entry, -5)) === '.phar') {
                $base = 'phar://' . realpath($path) . '/';
            } elseif (is_dir($path) && is_file($path . '/plugin.yml')) {
                $base = realpath($path) . '/';
            } else {
                continue;
            }
            try {
                $yml = @file_get_contents($base . 'plugin.yml');
                if ($yml === false) throw new \RuntimeException("no plugin.yml inside");
                $desc = new PluginDescription($yml);
                if (strtolower(substr((string) $desc->getMain(), -4)) === '.lua') continue;   /* a Lua plugin: the server runs it */
            } catch (\Throwable $e) {
                Bridge::log(3, "[PocketMine] Skipped $entry: " . $e->getMessage());
                continue;
            }
            if (!self::apiFits($desc)) {
                Bridge::log(2, "[PocketMine] Skipped " . $desc->getFullName() . ": it is for PocketMine API " . implode(', ', $desc->getCompatibleApis() ?: ['?'])
                    . " (made for a newer MCPE than 0.11.1). Emberstone runs plugins for API 1.0 to 1.12 (MCPE 0.11.1 and older).");
                continue;
            }
            if (isset($found[$desc->getName()])) {
                Bridge::log(2, "[PocketMine] Skipped $entry: another plugin is already called " . $desc->getName());
                continue;
            }
            $found[$desc->getName()] = [$desc, $base, $entry];
        }
        if (!$found) return;

        /* loadbefore: X loads before Y = Y soft-depends on X */
        $soft = [];
        foreach ($found as $name => [$desc]) {
            $soft[$name] = array_merge($soft[$name] ?? [], $desc->getSoftDepend());
            foreach ($desc->getLoadBefore() as $other) $soft[$other][] = $name;
        }

        $loaded = [];
        $pending = $found;
        while ($pending) {
            $progress = false;
            foreach ($pending as $name => [$desc, $base, $entry]) {
                $missing = array_filter($desc->getDepend(), fn($d) => !isset($found[$d]));
                if ($missing) {
                    Bridge::log(3, "[PocketMine] Skipped " . $desc->getFullName() . ": it needs " . implode(', ', $missing));
                    unset($pending[$name], $found[$name]);
                    $progress = true;
                    continue;
                }
                $wait = array_filter(array_merge($desc->getDepend(), $soft[$name] ?? []), fn($d) => isset($pending[$d]) && $d !== $name);
                if ($wait) continue;
                self::load($server, $desc, $base, $dir, $entry);
                unset($pending[$name]);
                $progress = true;
            }
            if (!$progress) {   /* plugins waiting on each other: load them anyway */
                foreach ($pending as $name => [$desc, $base, $entry]) self::load($server, $desc, $base, $dir, $entry);
                $pending = [];
            }
        }

        $pm = $server->getPluginManager();
        foreach ($pm->getPlugins() as $plugin) {
            $pm->enablePlugin($plugin);
            if ($plugin->isEnabled()) Bridge::log(0, "Loaded PocketMine plugin " . $plugin->getDescription()->getFullName());
        }
    }

    private static function apiFits(PluginDescription $d): bool {
        foreach ($d->getCompatibleApis() as $api) {
            $api = ltrim((string) $api, 'v');
            /* PocketMine 1.5's rule: same major (1), minor no higher than ours (12 = MCPE 0.11). 1.13+ was made for
               MCPE 0.12 and newer and may use things 0.11.1 doesn't have */
            if (preg_match('/^1(?:\.(\d+))?/', $api, $m) && (int) ($m[1] ?? 0) <= 12) return true;
        }
        return false;
    }

    /** blocked files per plugin base: files that stop PHP outright when loaded (found by testLoad) */
    private static array $blocked = [];

    /** a path under $dir, matching each part without caring about upper/lower case (plugins made on Windows) */
    public static function findCi(string $dir, string $rel): ?string {
        if (is_file($dir . $rel)) return $dir . $rel;
        $cur = rtrim($dir, '/');
        foreach (explode('/', $rel) as $part) {
            if ($part === '') continue;
            if (file_exists("$cur/$part")) { $cur = "$cur/$part"; continue; }
            $hit = null;
            foreach (@scandir($cur) ?: [] as $e) if (strcasecmp($e, $part) === 0) { $hit = $e; break; }
            if ($hit === null) return null;
            $cur = "$cur/$hit";
        }
        return is_file($cur) ? $cur : null;
    }

    private static function srcDir(string $base): string {
        foreach (@scandir($base) ?: [] as $e) if (strcasecmp($e, 'src') === 0 && is_dir($base . $e)) return $base . $e . '/';
        return $base . 'src/';
    }

    private static function autoloader(PluginDescription $d, string $base): void {
        $src = self::srcDir($base);
        $prefix = trim($d->getSrcNamespacePrefix(), '\\');
        spl_autoload_register(function ($class) use ($src, $base, $prefix) {
            if ($prefix !== '') {
                if (stripos($class, $prefix . '\\') !== 0) return;
                $rel = substr($class, strlen($prefix) + 1);
            } else {
                $rel = $class;
            }
            $rel = str_replace('\\', '/', $rel) . '.php';
            $file = self::findCi($src, $rel) ?? self::findCi($base, $rel);
            if ($file === null) return;
            if (isset(self::$blocked[$base][$file])) return;   /* would stop PHP: leave the class missing (a normal error) */
            require Compat::path($file);
        });
    }

    /** in a helper process: a stop of PHP (a fatal error) or a thrown error is written to $note */
    private static function guarded(callable $fn, string $note): void {
        register_shutdown_function(function () use ($note) {
            $e = error_get_last();
            if ($e && ($e['type'] & (E_ERROR | E_PARSE | E_CORE_ERROR | E_COMPILE_ERROR)))
                file_put_contents($note, "FATAL\t" . $e['message'] . ' (' . Bridge::short($e['file']) . ':' . $e['line'] . ")\n", FILE_APPEND);
        });
        try { $fn(); } catch (\Throwable $e) {
            file_put_contents($note, "FAIL\t" . $e->getMessage() . ' (' . Bridge::short($e->getFile()) . ':' . $e->getLine() . ")\n", FILE_APPEND);
            exit(2);
        }
        exit(0);
    }

    /** run one test step apart from this process; returns [exit ok, note text] */
    private static function isolated(string $step, PluginDescription $d, string $base, array $files, array $blocked, string $note): array {
        if (Child::canFork()) {
            $pid = pcntl_fork();
            if ($pid === -1) return [true, ''];
            if ($pid === 0) {
                Bridge::$silent = true;
                while (ob_get_level()) @ob_end_clean();
                self::guarded(fn() => self::step($step, $d, $base, $files, $blocked, $note), $note);
            }
            pcntl_waitpid($pid, $status);
            return [pcntl_wifexited($status) && pcntl_wexitstatus($status) === 0, (string) @file_get_contents($note)];
        }
        $ok = Child::runToEnd('test', ['step' => $step, 'base' => $base, 'files' => $files, 'blocked' => $blocked, 'note' => $note]);
        if ($ok === null) return [true, ''];   /* no helper: can't test, load it as PocketMine would */
        return [$ok, (string) @file_get_contents($note)];
    }

    /** one test step: 'files' loads every file (noting each first), 'main' loads the main class the real way */
    private static function step(string $step, PluginDescription $d, string $base, array $files, array $blocked, string $note): void {
        self::$blocked[$base] = $blocked;
        self::autoloader($d, $base);
        if ($step === 'files') {
            foreach ($files as $f) {
                if (isset($blocked[$f])) continue;
                file_put_contents($note, "AT\t$f\n", FILE_APPEND);
                try { require_once Compat::path($f); }
                catch (\Throwable $e) { file_put_contents($note, "SOFT\t$f\t" . $e->getMessage() . "\n", FILE_APPEND); }
            }
            file_put_contents($note, "END\n", FILE_APPEND);
            return;
        }
        if (!class_exists($d->getMain())) throw new \RuntimeException("main class " . $d->getMain() . " not found");
        if (!is_a($d->getMain(), PluginBase::class, true)) throw new \RuntimeException("main class " . $d->getMain() . " is not a PluginBase");
    }

    /** what a fresh helper process needs to find the plugins' classes */
    public static function childContext(): array {
        return ['cache' => Compat::cacheDir(), 'plugins' => array_map(fn($b) => [$b, self::$blocked[$b] ?? []], self::$bases)];
    }

    /** in a fresh helper process: the autoloaders of the plugins loaded so far */
    public static function childSetup(array $ctx): void {
        if (!empty($ctx['cache'])) Compat::useCacheDir($ctx['cache']);
        foreach ($ctx['plugins'] ?? [] as [$base, $blocked]) {
            try {
                $yml = @file_get_contents($base . 'plugin.yml');
                if ($yml === false) continue;
                self::$blocked[$base] = $blocked;
                self::autoloader(new PluginDescription($yml), $base);
                self::$bases[] = $base;
            } catch (\Throwable $e) {
            }
        }
    }

    /** in a fresh helper process: one test step (Child.php, job 'test') */
    public static function childTest(array $in): void {
        $base = (string) $in['base'];
        $note = (string) $in['note'];
        self::guarded(function () use ($in, $base, $note) {
            $yml = @file_get_contents($base . 'plugin.yml');
            if ($yml === false) throw new \RuntimeException("no plugin.yml inside");
            self::step((string) $in['step'], new PluginDescription($yml), $base, (array) $in['files'], (array) $in['blocked'], $note);
        }, $note);
    }

    /**
     * null if the plugin can start, otherwise why not. Like PocketMine, only the main class has to load; every other
     * file is tried too, and a file that would stop PHP outright is blocked (the plugin runs without it).
     */
    private static function testLoad(PluginDescription $d, string $base): ?string {
        if (!Child::canFork() && !Child::canSpawn()) return null;
        $note = tempnam(sys_get_temp_dir(), 'ncpm');
        $blocked = [];
        $files = [];
        $src = self::srcDir($base);
        if (is_dir($src)) {
            $it = new \RecursiveIteratorIterator(new \RecursiveDirectoryIterator($src, \FilesystemIterator::SKIP_DOTS));
            foreach ($it as $f) if (strtolower(substr((string) $f, -4)) === '.php') $files[] = str_replace('\\', '/', (string) $f);
            sort($files);
        }
        /* 1. every file, one at a time; a file that stops PHP is blocked and the scan goes on */
        for ($round = 0; $round < 20; ++$round) {
            file_put_contents($note, '');
            [$ok, $text] = self::isolated('files', $d, $base, $files, $blocked, $note);
            if (strpos($text, "END\n") !== false || $ok) break;
            if (!preg_match_all('/^AT\t(.+)$/m', $text, $m)) break;
            $bad = end($m[1]);
            if (isset($blocked[$bad])) break;
            $blocked[$bad] = true;
            preg_match('/^FATAL\t(.+)$/m', $text, $why);
            Bridge::log(2, "[PocketMine] " . $d->getName() . ": " . Bridge::short($bad) . " can't be loaded, the plugin runs without it" . (isset($why[1]) ? " (" . $why[1] . ")" : ""));
        }
        self::$blocked[$base] = $blocked;
        /* 2. the main class, loaded the way the real start does it */
        file_put_contents($note, '');
        [$ok, $text] = self::isolated('main', $d, $base, $files, $blocked, $note);
        @unlink($note);
        if ($ok) return null;
        return preg_match('/^(?:FATAL|FAIL)\t(.+)$/m', $text, $m) ? $m[1] : 'PHP stopped while loading it';
    }

    private static function load(Server $server, PluginDescription $d, string $base, string $dir, string $entry): void {
        $why = self::testLoad($d, $base);
        if ($why !== null) {
            Bridge::log(3, "[PocketMine] Skipped " . $d->getFullName() . " ($entry): $why");
            return;
        }
        try {
            self::autoloader($d, $base);
            self::$bases[] = $base;
            $main = $d->getMain();
            /** @var PluginBase $plugin */
            $plugin = new $main();
            $plugin->ncInit(null, $server, $d, $dir . $d->getName(), $base);
            $pm = $server->getPluginManager();
            foreach ($d->getPermissions() as $perm) $pm->addPermission($perm);
            foreach ($d->getCommands() as $key => $data) {
                if (strpos((string) $key, ':') !== false) continue;
                $data = is_array($data) ? $data : [];
                $cmd = new PluginCommand((string) $key, $plugin);
                if (isset($data['description'])) $cmd->setDescription((string) $data['description']);
                if (isset($data['usage'])) $cmd->setUsage((string) $data['usage']);
                if (isset($data['aliases']) && is_array($data['aliases'])) $cmd->setAliases(array_values(array_filter(array_map('strval', $data['aliases']), fn($a) => strpos($a, ':') === false)));
                if (isset($data['permission'])) $cmd->setPermission((string) $data['permission']);
                if (isset($data['permission-message'])) $cmd->setPermissionMessage((string) $data['permission-message']);
                $server->getCommandMap()->register($d->getName(), $cmd);
            }
            $pm->ncAdd($plugin);
            $plugin->onLoad();
        } catch (\Throwable $e) {
            Bridge::log(3, "[PocketMine] Could not load " . $d->getFullName() . ": " . Bridge::describe($e));
        }
    }
}
