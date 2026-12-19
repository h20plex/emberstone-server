<?php
/*
 * Work that runs apart from the plugins' process: test-loading a plugin, the world generators, async tasks.
 *
 * On Linux that is a copy of this program (fork): it already has every class loaded. Windows PHP can't
 * copy itself, so there a fresh PHP process is started instead (start.php --nc-child <job>) and told
 * which plugins are loaded, so it can find their classes. Either way the helper never speaks on the
 * server's channel (Bridge::$silent).
 *
 * A fresh process gets its job on stdin: one line with the length, then that many bytes of serialize().
 */
namespace emberstone;

final class Child {
    public static function canFork(): bool {
        return function_exists('pcntl_fork');
    }

    public static function canSpawn(): bool {
        return function_exists('proc_open') && PHP_BINARY !== '' && is_file(PHP_BINARY);
    }

    /**
     * start a fresh PHP for $job with $input (plus what it needs to find the plugins' classes).
     * Its stdout is a pipe (or, $quiet, thrown away: nobody reads it); its errors go where ours go.
     * Returns [process, stdin, stdout] (stdout null when $quiet) or null.
     */
    public static function spawn(string $job, array $input, bool $quiet = false): ?array {
        if (!self::canSpawn()) return null;
        $cmd = [PHP_BINARY, '-d', 'display_errors=stderr', '-d', 'memory_limit=512M', '-d', 'phar.readonly=1',
                dirname(__DIR__, 2) . '/start.php', '--nc-child', $job];
        $out = $quiet ? ['file', PHP_OS_FAMILY === 'Windows' ? 'NUL' : '/dev/null', 'w'] : ['pipe', 'w'];
        $p = @proc_open($cmd, [0 => ['pipe', 'r'], 1 => $out, 2 => STDERR], $pipes, null, null, ['bypass_shell' => true]);
        if (!is_resource($p)) return null;
        $input['ctx'] = Loader::childContext();
        $data = serialize($input);
        if (@fwrite($pipes[0], strlen($data) . "\n" . $data) === false) {
            @fclose($pipes[0]); if (!$quiet) @fclose($pipes[1]); @proc_terminate($p); @proc_close($p);
            return null;
        }
        @fflush($pipes[0]);
        return [$p, $pipes[0], $quiet ? null : $pipes[1]];
    }

    /** run a fresh helper to the end; true if it finished without an error (exit 0), null if it couldn't start */
    public static function runToEnd(string $job, array $input): ?bool {
        $c = self::spawn($job, $input, true);
        if ($c === null) return null;
        fclose($c[1]);
        return proc_close($c[0]) === 0;
    }

    /** the helper's side: start.php calls this instead of starting the plugins */
    public static function main(string $job): void {
        Bridge::$silent = true;
        $n = (int) fgets(STDIN);
        $data = '';
        while (strlen($data) < $n && !feof(STDIN)) {
            $r = fread(STDIN, $n - strlen($data));
            if ($r === false || $r === '') break;
            $data .= $r;
        }
        $in = @unserialize($data);
        if (!is_array($in)) exit(3);
        Loader::childSetup($in['ctx'] ?? []);
        switch ($job) {
            case 'test':  Loader::childTest($in); break;
            case 'gen':   GenWorker::childServe($in); break;
            case 'async': \pocketmine\scheduler\ServerScheduler::childAsync($in); break;
            default: exit(3);
        }
        exit(0);
    }
}
