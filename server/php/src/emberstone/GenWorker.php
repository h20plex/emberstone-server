<?php
namespace emberstone;

use pocketmine\level\SimpleChunkManager;
use pocketmine\utils\Random;

/*
 * The plugins' world generators run here: a copy of the PHP process (made once the plugins are
 * loaded, so it has their classes), listening on a socket the server opens from its chunk thread.
 * Windows PHP can't copy itself: there it is a fresh PHP (Child.php) that loads the plugins' classes,
 * listening on a local TCP port; it writes "<port> <key>" in the file the server names (.engine/gen.port), and the server
 * sends the key as its first line. It stops when the plugins' process goes (its control connection closes).
 * A request is "<class>\t<seed>\t<options json>\t<chunkX>\t<chunkZ>\n"; the answer is one status byte
 * (1 made, 0 failed), then the chunk's 32768 block ids and 16384 bytes of block data.
 * It never speaks to the server's normal channel, and it goes when the plugins stop.
 */
final class GenWorker {
    private static int $pid = 0;
    /** Windows: [process, stdin, stdout, control connection] */
    private static ?array $child = null;
    /** @var array<string,array{0:\pocketmine\level\generator\Generator,1:SimpleChunkManager}> */
    private static array $generators = [];

    /** @var array<string,bool> generator classes the running copy knows */
    private static array $known = [];

    /** start the copy, or start it again if it was made before $class's plugin was loaded */
    public static function start(?string $class = null): void {
        if (!Child::canFork() && !Child::canSpawn()) return;
        if ($class !== null) $class = ltrim($class, '\\');
        if ((self::$pid > 0 || self::$child !== null) && ($class === null || isset(self::$known[strtolower($class)]))) return;
        self::stop();
        self::$known = [];
        foreach (\pocketmine\level\generator\Generator::getGeneratorList() as $name)
            self::$known[strtolower(ltrim(\pocketmine\level\generator\Generator::getGenerator($name), '\\'))] = true;
        if ($class !== null && class_exists($class)) self::$known[strtolower($class)] = true;
        $path = Bridge::ask('gensock')[0] ?? '';
        if ($path === '') return;
        $parent = getmypid();
        @unlink($path);
        if (!Child::canFork()) { self::startChild($path); return; }
        $server = @stream_socket_server("unix://$path", $errno, $error);
        if (!$server) { Bridge::log(3, "[PocketMine] World generators can't run: $error"); return; }
        $pid = pcntl_fork();
        if ($pid === -1) { fclose($server); return; }
        if ($pid > 0) { self::$pid = $pid; fclose($server); return; }

        Bridge::$silent = true;
        while (ob_get_level()) @ob_end_clean();
        while (posix_getppid() === $parent) {
            $c = @stream_socket_accept($server, 1);
            if ($c) self::serve($c, fn() => posix_getppid() === $parent, null);
        }
        posix_kill(posix_getpid(), SIGKILL);   /* no shutdown code: it isn't the plugins' process */
    }

    /** the plugins are stopping: the copy goes too */
    public static function stop(): void {
        if (self::$pid > 0) { posix_kill(self::$pid, SIGKILL); pcntl_waitpid(self::$pid, $status); self::$pid = 0; }
        if (self::$child !== null) {
            [$p, $in, $out, $ctl] = self::$child;
            self::$child = null;
            if ($ctl) @fclose($ctl);
            @fclose($in);
            @fclose($out);
            @proc_terminate($p);
            @proc_close($p);
        }
    }

    /** Windows: start the fresh helper and hold its control connection */
    private static function startChild(string $path): void {
        $c = Child::spawn('gen', ['path' => $path]);
        if ($c === null) { Bridge::log(3, "[PocketMine] World generators can't run: PHP could not start a helper process"); return; }
        self::$child = [$c[0], $c[1], $c[2], null];
        $line = (string) fgets($c[2]);   /* "<port> <key>" once it listens */
        if (!preg_match('/^(\d+) ([0-9a-f]{32})/', $line, $m)) {
            self::stop();
            Bridge::log(3, "[PocketMine] World generators can't run: the helper process stopped (see .engine/php.log)");
            return;
        }
        $ctl = @stream_socket_client("tcp://127.0.0.1:{$m[1]}", $errno, $error, 10);
        if (!$ctl || @fwrite($ctl, $m[2] . "\n") === false) {
            self::stop();
            Bridge::log(3, "[PocketMine] World generators can't run: $error");
            return;
        }
        self::$child[3] = $ctl;
    }

    /** the fresh helper's side (Child.php, job 'gen') */
    public static function childServe(array $in): void {
        $path = (string) ($in['path'] ?? '');
        $server = @stream_socket_server('tcp://127.0.0.1:0', $errno, $error);
        if (!$server || $path === '') { fwrite(STDERR, "World generators can't run: $error\n"); exit(1); }
        $name = (string) stream_socket_get_name($server, false);
        $port = (int) substr($name, strrpos($name, ':') + 1);
        $key = bin2hex(random_bytes(16));
        fwrite(STDOUT, "$port $key\n");
        fflush(STDOUT);
        /* the first connection is the plugins' process: while it stays open, this helper runs */
        $ctl = @stream_socket_accept($server, 30);
        if (!$ctl || !hash_equals($key, rtrim((string) fgets($ctl), "\r\n"))) exit(1);
        $alive = function () use ($ctl): bool {
            $r = [$ctl]; $w = $e = null;
            if (@stream_select($r, $w, $e, 0) === false) return false;
            if (!$r) return true;
            $d = @fread($ctl, 64);
            return $d !== '' && $d !== false;
        };
        @file_put_contents("$path.tmp", "$port $key\n");
        @rename("$path.tmp", $path);
        while ($alive()) {
            $r = [$server, $ctl]; $w = $e = null;
            if (@stream_select($r, $w, $e, 1) === false) break;
            if (!in_array($server, $r, true)) continue;
            $c = @stream_socket_accept($server, 0);
            if ($c) self::serve($c, $alive, $key);
        }
        @unlink($path);
        exit(0);
    }

    /** answer one connection until it closes; $key: the first line must be it (Windows) */
    private static function serve($c, callable $alive, ?string $key): void {
        stream_set_timeout($c, 5);
        if ($key !== null && !hash_equals($key, rtrim((string) fgets($c), "\r\n"))) { fclose($c); return; }
        while ($alive()) {
            $line = fgets($c);
            if ($line === false) {
                if (feof($c)) break;
                continue;   /* nothing asked for a while */
            }
            $f = explode("\t", rtrim($line, "\r\n"));
            [$ok, $ids, $data] = count($f) >= 5 ? self::make($f[0], (int) $f[1], $f[2], (int) $f[3], (int) $f[4]) : [0, '', ''];
            if (!$ok) { $ids = str_repeat("\0", 32768); $data = str_repeat("\0", 16384); }
            if (@fwrite($c, chr($ok) . $ids . $data) === false) break;
        }
        fclose($c);
    }

    private static function make(string $class, int $seed, string $options, int $cx, int $cz): array {
        try {
            $key = "$class|$seed|$options";
            if (!isset(self::$generators[$key])) {
                if (!class_exists($class)) throw new \RuntimeException("no class $class");
                $settings = json_decode($options, true);
                $gen = new $class(is_array($settings) ? $settings : []);
                $m = new SimpleChunkManager($seed);
                $gen->init($m, new Random($seed));
                self::$generators[$key] = [$gen, $m];
            }
            [$gen, $m] = self::$generators[$key];
            /* the chunk and its neighbours are made first, so trees and ores can reach across */
            for ($x = $cx - 1; $x <= $cx + 1; ++$x) for ($z = $cz - 1; $z <= $cz + 1; ++$z) {
                $chunk = $m->getChunk($x, $z);
                if (!$chunk->isGenerated()) { $gen->generateChunk($x, $z); $m->getChunk($x, $z)->setGenerated(true); }
            }
            $chunk = $m->getChunk($cx, $cz);
            if (!$chunk->isPopulated()) { $gen->populateChunk($cx, $cz); $chunk->setPopulated(true); }
            $chunk = $m->getChunk($cx, $cz);
            $out = [1, $chunk->ids, $chunk->data];
            $m->trim(600);
            return $out;
        } catch (\Throwable $e) {
            static $said = [];
            if (!isset($said[$class])) { $said[$class] = true; fwrite(STDERR, "World generator $class: " . Bridge::describe($e) . "\n"); }
            return [0, '', ''];
        }
    }

    /** where the generator says players should appear (it makes the chunk there first) */
    public static function spawnOf(string $class, int $seed, array $settings): ?array {
        try {
            $gen = new $class($settings);
            $m = new SimpleChunkManager($seed);
            $gen->init($m, new Random($seed));
            $s = $gen->getSpawn();
            $x = (int) floor($s->x); $z = (int) floor($s->z);
            $gen->generateChunk($x >> 4, $z >> 4);
            $s = $gen->getSpawn();
            $x = (int) floor($s->x); $z = (int) floor($s->z);
            $y = max(1, min(126, (int) floor($s->y)));
            while ($y < 126 && ($m->getBlockIdAt($x, $y, $z) !== 0 || $m->getBlockIdAt($x, $y + 1, $z) !== 0)) ++$y;   /* room to stand */
            return [$x, $y, $z];
        } catch (\Throwable $e) {
            return null;
        }
    }
}
