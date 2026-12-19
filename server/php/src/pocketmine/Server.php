<?php
/*
 * The server, as PocketMine plugins see it. Everything here asks the real
 * Emberstone server (through emberstone\Bridge) or tells it what to do.
 */
namespace pocketmine;

use emberstone\Bridge;
use emberstone\Loader;
use pocketmine\block\Block;
use pocketmine\command\CommandSender;
use pocketmine\command\ConsoleCommandSender;
use pocketmine\command\PluginCommand;
use pocketmine\command\SimpleCommandMap;
use pocketmine\event\block\BlockBreakEvent;
use pocketmine\event\block\BlockPlaceEvent;
use pocketmine\event\entity\EntityDamageByEntityEvent;
use pocketmine\event\entity\EntityDamageEvent;
use pocketmine\event\player\PlayerChatEvent;
use pocketmine\event\player\PlayerCommandPreprocessEvent;
use pocketmine\event\player\PlayerInteractEvent;
use pocketmine\event\player\PlayerJoinEvent;
use pocketmine\event\player\PlayerPreLoginEvent;
use pocketmine\event\player\PlayerLoginEvent;
use pocketmine\event\player\PlayerMoveEvent;
use pocketmine\event\player\PlayerDeathEvent;
use pocketmine\event\block\SignChangeEvent;
use pocketmine\math\Vector3;
use pocketmine\event\player\PlayerRespawnEvent;
use pocketmine\event\server\DataPacketReceiveEvent;
use pocketmine\network\protocol\InteractPacket;
use pocketmine\level\Location;
use pocketmine\event\player\PlayerQuitEvent;
use pocketmine\event\server\ServerCommandEvent;
use pocketmine\item\Item;
use pocketmine\level\Level;
use pocketmine\level\Position;
use pocketmine\permission\BanList;
use pocketmine\plugin\PluginManager;
use pocketmine\scheduler\ServerScheduler;
use pocketmine\utils\MainLogger;
use pocketmine\utils\TextFormat;

class Server {
    use \emberstone\Unsupported;

    const BROADCAST_CHANNEL_ADMINISTRATIVE = "pocketmine.broadcast.admin";
    const BROADCAST_CHANNEL_USERS = "pocketmine.broadcast.user";

    /** PocketMine API versions Emberstone speaks (MCPE 0.11 era) */
    const API_VERSION = "1.12.0";

    private static $instance = null;

    private string $dataPath;
    private string $pluginPath;
    private string $serverName;
    private int $port;
    private int $maxPlayers;
    private string $emberstoneVersion;
    private Level $level;
    private PluginManager $pluginManager;
    private ServerScheduler $scheduler;
    private SimpleCommandMap $commandMap;
    private MainLogger $logger;
    private ConsoleCommandSender $console;
    private int $tick = 0;
    /** @var Player[] lower-case name => player */
    private array $players = [];

    public static function getInstance() { return self::$instance; }

    public static function ncBoot(string $home, string $name, int $port, int $max, string $version, string $levelName): void {
        $s = new Server();
        self::$instance = $s;
        $s->dataPath = rtrim($home, '/') . '/';
        $s->pluginPath = $s->dataPath . 'plugins/';
        $s->serverName = $name;
        $s->port = $port;
        $s->maxPlayers = $max;
        $s->emberstoneVersion = $version;
        $s->logger = new MainLogger();
        $s->console = new ConsoleCommandSender();
        $s->level = new Level($levelName);
        $s->pluginManager = new PluginManager();
        $s->scheduler = new ServerScheduler();
        $s->commandMap = new SimpleCommandMap();
        Bridge::act('perms', '*');   /* what plugins gave players before is gone */
        \emberstone\Permissions::register($s->pluginManager);
        foreach (Bridge::ask('players') as $n) if ($n !== '') $s->players[strtolower($n)] = new Player($n);
        Loader::loadAll($s, $s->pluginPath);
        /* worlds made by a plugin's generator get their new chunks from a copy of this process */
        if (array_diff(\pocketmine\level\generator\Generator::getGeneratorList(), ['normal', 'default', 'flat'])) \emberstone\GenWorker::start();
    }

    /* ---------------- messages from the Emberstone server ---------------- */

    private function player(string $name): Player {
        $k = strtolower($name);
        return $this->players[$k] ??= new Player($name);
    }

    /** @return string[] "0" cancelled, "1" go on, "2" + new text */
    public function ncEvent(string $event, string $name, string $text): array {
        switch ($event) {
            case 'login': {   /* before the game makes the player: text = their address */
                $p = $this->player($name);
                $p->ncLoggingIn($text);
                foreach ([new PlayerPreLoginEvent($p, "Plugin reason"), new PlayerLoginEvent($p, "Plugin reason")] as $ev) {
                    $this->pluginManager->callEvent($ev);
                    if ($ev->isCancelled()) {
                        unset($this->players[strtolower($name)]);
                        return ['2', (string) $ev->getKickMessage()];
                    }
                }
                return ['1'];
            }
            case 'join': {
                $p = $this->player($name);
                $p->ncJoined();
                $this->pluginManager->callEvent(new PlayerJoinEvent($p, TextFormat::YELLOW . $name . " joined the game"));
                return ['1'];
            }
            case 'leave': {
                $p = $this->player($name);
                $this->pluginManager->callEvent(new PlayerQuitEvent($p, TextFormat::YELLOW . $name . " left the game"));
                $p->ncGone();
                Bridge::act('perms', $name, '');
                unset($this->players[strtolower($name)]);
                return ['1'];
            }
            case 'chat': {
                $p = $this->player($name);
                /* PocketMine sends every chat line through the command check first (SimpleAuth stops chat there) */
                $pre = new PlayerCommandPreprocessEvent($p, $text);
                $this->pluginManager->callEvent($pre);
                if ($pre->isCancelled()) return ['0'];
                $said = (string) $pre->getMessage();
                $ev = new PlayerChatEvent($p, $said);
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                $format = $ev->getFormat();
                if ($ev->getMessage() === $text && $format === "chat.type.text" && $p->getDisplayName() === $name) return ['1'];
                if ($format === "chat.type.text") $format = "<%s> %s";
                return ['2', @sprintf($format, $p->getDisplayName(), $ev->getMessage())];
            }
            case 'command': {
                if ($name === '') {
                    $ev = new ServerCommandEvent($this->console, $text);
                } else {
                    $ev = new PlayerCommandPreprocessEvent($this->player($name), '/' . $text);
                }
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'break': {   /* "x y z id meta", then the game's drops "id:aux:count ..." ("?" not known) */
                $lines = explode("\n", $text, 2);
                [$x, $y, $z, $id, $meta] = array_map('intval', explode(' ', $lines[0]) + [0, 0, 0, 0, 0]);
                $p = $this->player($name);
                $block = Block::get($id, $meta, new Position($x, $y, $z, $p->getLevel()));
                $ev = new BlockBreakEvent($p, $block, $p->getInventory()->getItemInHand(), $p->isCreative());
                $game = trim($lines[1] ?? '?');
                if ($game !== '?') {
                    $drops = [];
                    foreach ($game === '' ? [] : explode(' ', $game) as $d) {
                        [$did, $daux, $dcount] = array_map('intval', explode(':', $d) + [0, 0, 1]);
                        $drops[] = [$did, $daux, $dcount];
                    }
                    $ev->ncGameDrops($drops);
                }
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                $changed = $ev->ncChangedDrops();
                return $changed === null ? ['1'] : ['2', 'drops ' . $changed];
            }
            case 'held': {   /* "id meta inventorySlot hotbarSlot" */
                [$id, $meta, $inv, $hot] = array_map('intval', explode(' ', $text) + [0, 0, 0, 0]);
                $ev = new \pocketmine\event\player\PlayerItemHeldEvent($this->player($name), Item::get($id, $meta), $inv, $hot);
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'blockupdate': {   /* "x y z id meta": the game is about to update this block */
                [$x, $y, $z, $id, $meta] = array_map('intval', explode(' ', $text) + [0, 0, 0, 0, 0]);
                $ev = new \pocketmine\event\block\BlockUpdateEvent(Block::get($id, $meta, new Position($x, $y, $z, $this->level)));
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'place': {
                [$x, $y, $z, $face, $id, $nx, $ny, $nz, $refused] = array_map('intval', explode(' ', $text) + array_fill(0, 9, 0));
                $p = $this->player($name);
                $against = Block::get($id, 0, new Position($x, $y, $z, $p->getLevel()));
                $hand = $p->getInventory()->getItemInHand();
                $ev = new PlayerInteractEvent($p, $hand, $against, $face, PlayerInteractEvent::RIGHT_CLICK_BLOCK);
                if ($refused) $ev->setCancelled();   /* spawn protection: plugins still hear it (join signs) */
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                $at = new Position($nx, $ny, $nz, $p->getLevel());
                /* items that place a block: the block itself, or the one the item stands for (sign, door, seeds...) */
                static $places = [323 => 63, 324 => 64, 330 => 71, 355 => 26, 338 => 83, 354 => 92, 295 => 59, 391 => 141,
                                  392 => 142, 361 => 104, 362 => 105, 390 => 140, 458 => 244, 326 => 8, 327 => 10];
                $hid = $hand->getId();
                $placed = Block::get($hid > 0 && $hid < 256 ? $hid : ($places[$hid] ?? 0), $hid < 256 ? $hand->getDamage() : 0, $at);
                $replaced = $p->getLevel()->getBlock($at);
                $ev = new BlockPlaceEvent($p, $placed, $replaced, $against, $hand);
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'damage': {   /* "damage cause attacker" */
                $parts = explode(' ', $text, 3);
                $damage = (int) $parts[0];
                $cause = (int) ($parts[1] ?? EntityDamageEvent::CAUSE_CUSTOM);
                $attacker = trim($parts[2] ?? '');
                $victim = $this->player($name);
                $ev = $attacker !== ''
                    ? new EntityDamageByEntityEvent($this->player($attacker), $victim, $cause, $damage)
                    : new EntityDamageEvent($victim, $cause, $damage);
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                if ($victim !== null) $victim->setLastDamageCause($ev);
                return $ev->ncChanged() ? ['2', (string) max(0, (int) round($ev->getFinalDamage()))] : ['1'];
            }
            case 'use': {   /* clicking with an item in the air: "id aux count" */
                [$id, $aux, $count] = array_map('intval', explode(' ', $text) + [0, 0, 0]);
                $p = $this->player($name);
                $hand = $id > 0 ? Item::get($id, $aux, $count) : Item::get(0, 0, 0);
                $ev = new PlayerInteractEvent($p, $hand, new Vector3(0, 0, 0), -1, PlayerInteractEvent::RIGHT_CLICK_AIR);
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'touch': {   /* left click on a block (starting to break it): "x y z face" */
                [$x, $y, $z, $face] = array_map('intval', explode(' ', $text) + [0, 0, 0, 0]);
                $p = $this->player($name);
                $block = $p->getLevel()->getBlock(new Vector3($x, $y, $z));
                $ev = new PlayerInteractEvent($p, $p->getInventory()->getItemInHand(), $block, $face, PlayerInteractEvent::LEFT_CLICK_BLOCK);
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'death': {   /* "cause killer" -> "<nodrops><message changed><message>" */
                $parts = explode(' ', $text, 2);
                $p = $this->player($name);
                $drops = array_values($p->getInventory()->getContents());
                $killer = trim($parts[1] ?? '');
                $msg = $killer !== '' ? "$name was killed by $killer" : "$name died";
                $ev = new PlayerDeathEvent($p, $drops, $msg);
                $this->pluginManager->callEvent($ev);
                $nodrops = count($ev->getDrops()) === 0 && count($drops) > 0;
                $keep = $ev->getKeepInventory() && count($drops) > 0;
                $m = $ev->getDeathMessage();
                if (is_object($m) && method_exists($m, 'getText')) $m = $m->getText();
                $changed = (string) $m !== $msg;
                if (!$nodrops && !$keep && !$changed) return ['1'];
                return ['2', ($keep ? '2' : ($nodrops ? '1' : '0')) . ($changed ? '1' : '0') . str_replace(["\t", "\n"], ' ', (string) $m)];
            }
            case 'sign': {   /* "x y z" then the 4 lines, one per line */
                $lines = explode("\n", $text);
                [$x, $y, $z] = array_map('intval', explode(' ', array_shift($lines)) + [0, 0, 0]);
                $lines = array_slice(array_pad($lines, 4, ''), 0, 4);
                $p = $this->player($name);
                $ev = new SignChangeEvent($p->getLevel()->getBlock(new Vector3($x, $y, $z)), $p, $lines);
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                return $ev->getLines() === $lines ? ['1'] : ['2', implode("\n", array_map(fn($l) => str_replace("\n", " ", (string) $l), $ev->getLines()))];
            }
            case 'drop': {   /* "id aux count" */
                [$id, $aux, $count] = array_map('intval', explode(' ', $text) + [0, 0, 0]);
                $p = $this->player($name);
                $item = Item::get($id, $aux, $count);
                $ev = new \pocketmine\event\player\PlayerDropItemEvent($p, $item);
                $this->pluginManager->callEvent($ev);
                if ($ev->isCancelled()) return ['0'];
                $action = new \pocketmine\inventory\transaction\NcAction($p->getInventory(), -1, $item, Item::get(Item::AIR, 0, 0));
                $ev = new \pocketmine\event\inventory\InventoryTransactionEvent(new \pocketmine\inventory\transaction\NcTransaction($p, [$action]));
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'move': {   /* "fromX fromY fromZ toX toY toZ yaw pitch" (feet) */
                $v = array_map('floatval', explode(' ', $text) + array_fill(0, 8, '0'));
                $p = $this->player($name);
                $ev = new PlayerMoveEvent($p, new Location($v[0], $v[1], $v[2], $v[6], $v[7], $p->getLevel()),
                                              new Location($v[3], $v[4], $v[5], $v[6], $v[7], $p->getLevel()));
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
            case 'respawn': {   /* "x y z world": where they will be; setRespawnPosition moves it */
                $f = explode(' ', $text);
                $p = $this->player($name);
                $level = isset($f[3]) ? ($this->getLevelByName($f[3]) ?? $p->getLevel()) : $p->getLevel();
                $pos = new Position((float) $f[0], (float) ($f[1] ?? 0), (float) ($f[2] ?? 0), $level);
                $ev = new PlayerRespawnEvent($p, $pos);
                $this->pluginManager->callEvent($ev);
                $to = $ev->getRespawnPosition();
                if (!$to instanceof Vector3 || ($to->getX() == $pos->getX() && $to->getY() == $pos->getY() && $to->getZ() == $pos->getZ()
                        && (!$to instanceof Position || $to->level === null || $to->level === $level))) return ['1'];
                $tl = ($to instanceof Position && $to->level !== null) ? $to->level : $level;
                return ['2', $to->getX() . ' ' . $to->getY() . ' ' . $to->getZ() . ' ' . $tl->getFolderName()];
            }
            case 'packet': {   /* "interact <action> <entity id>" */
                $f = explode(' ', $text);
                $p = $this->player($name);
                if (($f[0] ?? '') !== 'interact') return ['1'];
                $pk = new InteractPacket();
                $pk->action = (int) ($f[1] ?? 0);
                $pk->target = (int) ($f[2] ?? 0);
                $pk->eid = $p->getId();
                $ev = new DataPacketReceiveEvent($p, $pk);
                $this->pluginManager->callEvent($ev);
                return [$ev->isCancelled() ? '0' : '1'];
            }
        }
        return ['1'];
    }

    /* PocketMine: send one game message to several players */
    public static function broadcastPacket(array $players, \pocketmine\network\protocol\DataPacket $packet) {
        foreach ($players as $player) if ($player instanceof Player) $player->dataPacket(clone $packet);
    }

    public function ncCommand(string $sender, string $label, string $args): bool {
        $command = $this->commandMap->getCommand($label);
        if ($command === null) return false;
        $who = $sender === '' ? $this->console : $this->player($sender);
        $argv = array_values(array_filter(explode(' ', trim($args)), fn($a) => $a !== ''));
        try {
            $command->execute($who, $label, $argv);
        } catch (\Throwable $e) {
            $who->sendMessage(TextFormat::RED . "An error happened while running that command.");
            Bridge::log(3, "[PocketMine] /$label: " . Bridge::describe($e));
        }
        return true;
    }

    public function ncTick(): void {
        $this->scheduler->mainThreadHeartbeat(++$this->tick);
        \pocketmine\entity\Entity::ncTickAll();   /* the plugins' creatures follow the game's */
    }

    public function ncList(): string {
        $names = [];
        foreach ($this->pluginManager->getPlugins() as $p) $names[] = $p->getName() . ($p->isEnabled() ? '' : ' (off)');
        return implode(', ', $names);
    }

    /** the plugin command names (and other names) this player may use, for /help */
    public function ncHelp(string $name): string {
        $p = $this->getPlayerExact($name);
        if ($p === null) return '';
        $out = [];
        foreach ($this->commandMap->getCommands() as $label => $cmd)
            if (!$cmd instanceof \emberstone\ServerCommand && $cmd->testPermissionSilent($p)) $out[] = $label;
        return implode(' ', array_unique($out));
    }

    public function ncShutdown(): void {
        \emberstone\GenWorker::stop();
        $this->pluginManager->disablePlugins();
        $this->scheduler->cancelAllTasks();
    }

    /* ---------------- about the server ---------------- */

    public function getName() { return "Emberstone Server"; }
    public function getPocketMineVersion() { return "1.4.1 (Emberstone " . $this->emberstoneVersion . ")"; }
    public function getCodename() { return "Emberstone"; }
    public function getVersion() { return "0.11.1"; }
    public function getApiVersion() { return self::API_VERSION; }
    public function getDataPath() { return $this->dataPath; }
    public function getPluginPath() { return $this->pluginPath; }
    public function getMaxPlayers() { return $this->maxPlayers; }
    public function getPort() { return $this->port; }
    public function getIp() { return "0.0.0.0"; }
    public function getServerName() { return $this->serverName; }
    public function getMotd() { return $this->serverName; }
    private $ncNetwork = null;
    public function getNetwork() { return $this->ncNetwork ??= new \pocketmine\network\Network(); }
    public function getServerUniqueId() { return md5($this->dataPath); }
    public function isRunning() { return true; }
    public function getTick() { return $this->tick; }
    public function getTicksPerSecond() { return 20.0; }
    public function getTicksPerSecondAverage() { return 20.0; }
    public function getTickUsage() { return 0.0; }
    public function getTickUsageAverage() { return 0.0; }
    public function getViewDistance() { return 4; }
    public function getLogger() { return $this->logger; }
    public function getScheduler() { return $this->scheduler; }
    public function getPluginManager() { return $this->pluginManager; }
    public function getCommandMap() { return $this->commandMap; }
    public function getConsoleSender() { return $this->console; }
    public function getLoader() { return null; }
    private $ncLanguage = null;
    public function getLanguage() { return $this->ncLanguage ??= new \pocketmine\lang\BaseLang("eng"); }

    /* server.properties */
    private function properties(): array {
        $out = [];
        foreach (@file($this->dataPath . 'server.properties', FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            if ($line === '' || $line[0] === '#' || strpos($line, '=') === false) continue;
            [$k, $v] = explode('=', $line, 2);
            $out[trim($k)] = trim($v);
        }
        return $out;
    }
    public function getConfigString($variable, $defaultValue = "") { return $this->properties()[$variable] ?? $defaultValue; }
    public function getConfigInt($variable, $defaultValue = 0) { return (int) ($this->properties()[$variable] ?? $defaultValue); }
    public function getConfigBoolean($variable, $defaultValue = false) {
        $v = $this->properties()[$variable] ?? null;
        if ($v === null) return $defaultValue;
        return in_array(strtolower($v), ['on', 'true', '1', 'yes'], true);
    }
    /* saved to server.properties at once; used at once where the server can (pvp, difficulty, white-list...) */
    public function setConfigString($variable, $value) { $this->ncSetProp((string) $variable, (string) $value); }
    public function setConfigInt($variable, $value) { $this->ncSetProp((string) $variable, (string) (int) $value); }
    public function setConfigBool($variable, $value) { $this->ncSetProp((string) $variable, $value ? 'true' : 'false'); }
    private function ncSetProp(string $key, string $value) {
        Bridge::act('setprop', $key, $value);
        Bridge::ask('serverinfo');   /* waits until the server has saved it: getConfig* read the file */
    }
    public function getProperty($variable, $defaultValue = null) { return $defaultValue; }

    public function getGamemode() { return strtolower($this->getConfigString('gamemode', 'survival')) === 'creative' ? 1 : 0; }
    public function getDefaultGamemode() { return $this->getGamemode(); }
    public function getForceGamemode() { return $this->getConfigBoolean('force-gamemode'); }
    public static function getGamemodeString($mode) { return [0 => "SURVIVAL", 1 => "CREATIVE", 2 => "ADVENTURE", 3 => "SPECTATOR"][(int) $mode] ?? "UNKNOWN"; }
    public static function getGamemodeFromString($str) {
        switch (strtolower(trim((string) $str))) {
            case (string) Player::SURVIVAL: case "survival": case "s": return Player::SURVIVAL;
            case (string) Player::CREATIVE: case "creative": case "c": return Player::CREATIVE;
            case (string) Player::ADVENTURE: case "adventure": case "a": return Player::ADVENTURE;
            case (string) Player::SPECTATOR: case "spectator": case "view": case "v": return Player::SPECTATOR;
        }
        return -1;
    }
    public function getDifficulty() { return ['peaceful' => 0, 'easy' => 1, 'normal' => 2, 'hard' => 3][$this->getConfigString('difficulty', 'normal')] ?? 2; }
    public static function getDifficultyFromString($str) {
        return ['0' => 0, 'peaceful' => 0, 'p' => 0, '1' => 1, 'easy' => 1, 'e' => 1, '2' => 2, 'normal' => 2, 'n' => 2, '3' => 3, 'hard' => 3, 'h' => 3][strtolower(trim((string) $str))] ?? -1;
    }
    public function hasWhitelist() { return $this->getConfigBoolean('white-list'); }
    public function getSpawnRadius() { return $this->getConfigInt('spawn-protection', 16); }
    public function getAllowFlight() { return false; }
    public function isHardcore() { return false; }
    public function getLevelType() { return $this->getConfigString('level-type', 'INFINITE'); }
    public function getGenerateStructures() { return true; }

    /* ---------------- players ---------------- */

    public function getOnlinePlayers() {
        $now = [];
        foreach (Bridge::ask('players') as $n) {
            if ($n === '') continue;
            $now[strtolower($n)] = $this->players[strtolower($n)] ?? new Player($n);
        }
        $this->players = $now;
        return array_values($now);
    }

    public function getPlayer($name) {
        $found = null;
        $name = strtolower((string) $name);
        $delta = PHP_INT_MAX;
        foreach ($this->getOnlinePlayers() as $player) {
            if (stripos($player->getName(), $name) === 0) {
                $d = strlen($player->getName()) - strlen($name);
                if ($d < $delta) { $found = $player; $delta = $d; }
                if ($d === 0) break;
            }
        }
        return $found;
    }

    public function getPlayerExact($name) {
        foreach ($this->getOnlinePlayers() as $player) if (strcasecmp($player->getName(), (string) $name) === 0) return $player;
        return null;
    }

    public function matchPlayer($partialName) {
        $partialName = strtolower((string) $partialName);
        $matched = [];
        foreach ($this->getOnlinePlayers() as $player) {
            if (strtolower($player->getName()) === $partialName) return [$player];
            if (stripos($player->getName(), $partialName) !== false) $matched[] = $player;
        }
        return $matched;
    }

    public function getOfflinePlayer($name) { return $this->getPlayerExact($name) ?? new OfflinePlayer($this, $name); }

    public function isOp($name) { return (int) (Bridge::ask('op', $name)[0] ?? 0) > 0; }
    public function addOp($name) { Bridge::act('run', '', 'op ' . $name); }
    public function removeOp($name) { Bridge::act('run', '', 'deop ' . $name); }
    /* the op and whitelist files as PocketMine hands them out (a Config list; change them through addOp / addWhitelist) */
    public function getOPs() { return $this->ncNameList("ops.txt"); }
    public function getWhitelist() { return $this->ncNameList("white-list.txt"); }
    /* PocketMine's files hold lower-case names and no comments; ours have a comment line and names as typed */
    private function ncNameList(string $file) {
        $c = new \pocketmine\utils\Config($this->dataPath . $file, \pocketmine\utils\Config::ENUM);
        foreach ($c->getAll(true) as $k) {
            $c->remove($k);
            $k = strtolower(trim((string) $k));
            if ($k !== '' && $k[0] !== '#') $c->set($k, true);
        }
        return $c;
    }

    public function getNameBans() { return new BanList($this->dataPath . 'banned-players.txt'); }
    public function getIPBans() { return new BanList($this->dataPath . 'banned-ips.txt', true); }
    public function isWhitelisted($name) {
        if (!$this->hasWhitelist() || $this->isOp($name)) return true;
        foreach (@file($this->dataPath . 'white-list.txt', FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            $n = trim(explode('|', $line, 2)[0]);
            if ($n !== '' && $n[0] !== '#' && strcasecmp($n, (string) $name) === 0) return true;
        }
        return false;
    }
    public function addWhitelist($name) { Bridge::act('run', '', 'whitelist add ' . $name); }
    public function removeWhitelist($name) { Bridge::act('run', '', 'whitelist remove ' . $name); }

    /* ---------------- talking ---------------- */

    public function broadcastMessage($message, $recipients = null) {
        if (is_object($message) && method_exists($message, 'getText')) $message = $message->getText();
        if (!is_array($recipients)) {
            foreach (explode("\n", (string) $message) as $line) Bridge::act('broadcast', $line);
            return count($this->getOnlinePlayers());
        }
        foreach ($recipients as $r) if ($r instanceof CommandSender) $r->sendMessage($message);
        return count($recipients);
    }

    public function broadcastTip($tip, $recipients = null) { return $this->broadcastMessage($tip, $recipients); }
    public function broadcastPopup($popup, $recipients = null) { return $this->broadcastMessage($popup, $recipients); }

    public function broadcast($message, $permissions) {
        $count = 0;
        foreach ($this->getOnlinePlayers() as $p) {
            foreach (explode(';', (string) $permissions) as $perm) {
                if ($p->hasPermission($perm)) { $p->sendMessage($message); $count++; break; }
            }
        }
        $this->console->sendMessage($message);
        return $count;
    }

    /* ---------------- commands ---------------- */

    public function dispatchCommand(CommandSender $sender, $commandLine) { return $this->commandMap->dispatch($sender, $commandLine); }

    public function getPluginCommand($name) {
        $command = $this->commandMap->getCommand($name);
        return $command instanceof PluginCommand ? $command : null;
    }

    /* ---------------- the world ---------------- */

    public function getDefaultLevel() { return $this->level; }

    /* ---- worlds: each one the game's own level (Emberstone loads more than one at a time) ---- */
    private array $ncLevels = [];
    /** the Level object for a loaded world's folder (made the first time) */
    public function ncLevel(string $folder): Level {
        if (strcasecmp($folder, $this->level->getFolderName()) === 0) return $this->level;
        $k = strtolower($folder);
        if (!isset($this->ncLevels[$k])) $this->ncLevels[$k] = new Level($folder, $this->ncLevelId($folder));
        return $this->ncLevels[$k];
    }
    private function ncLevelId(string $folder): int {
        foreach (Bridge::ask('worlds') as $i => $f) if (strcasecmp($f, $folder) === 0) return $i + 1;
        return 0;
    }
    public function getLevels() {
        $out = [];
        foreach (Bridge::ask('worlds') as $f) { if ($f === '') continue; $l = $this->ncLevel($f); $out[$l->getId()] = $l; }
        return $out;
    }
    public function getLevel($levelId) { return $this->getLevels()[(int) $levelId] ?? null; }
    /* "world" is PocketMine's default world name; plugins that hard-code it mean the main world */
    public function getLevelByName($name) {
        if ($name instanceof Level) return $name;   /* some plugins pass the world itself */
        if (!is_scalar($name)) return null;          /* PocketMine compared names with ===: no match, no crash */
        $name = (string) $name;
        if (strcasecmp($name, $this->level->getName()) === 0 || strcasecmp($name, 'world') === 0) return $this->level;
        foreach (Bridge::ask('worlds') as $f) if ($f !== '' && strcasecmp($f, $name) === 0) return $this->ncLevel($f);
        return null;
    }
    public function isLevelLoaded($name) { return $this->getLevelByName($name) !== null; }
    public function isLevelGenerated($name) {
        return $this->isLevelLoaded($name) || (Bridge::ask('worldexists', (string) $name)[0] ?? '0') === '1';
    }
    /** a world folder in worlds/: the game opens it (as it opens the main one) */
    public function loadLevel($name) {
        if ($name instanceof Level) return true;
        if (!is_scalar($name)) return false;
        $name = (string) $name;
        if ($this->isLevelLoaded($name)) return true;
        if (!$this->isLevelGenerated($name)) {
            Bridge::log(2, "[PocketMine] Can't load world \"$name\": there is no worlds/$name folder");
            return false;
        }
        /* a world a plugin's generator makes: that generator must be ready before its chunks are asked for */
        $genFile = $this->getDataPath() . "worlds/$name/generator.txt";
        if (is_file($genFile) && preg_match('/^class=(.+)$/m', (string) file_get_contents($genFile), $m) && trim($m[1]) !== '')
            \emberstone\GenWorker::start(trim($m[1]));
        if ((int) (Bridge::ask('loadworld', $name, 0, 0, 1)[0] ?? -1) < 0) return false;
        $this->ncLevelLoaded($this->ncLevel($name));
        return true;
    }
    /**
     * A new world. The game's own generators: normal, flat (also "old"). Emberstone's: "void". Any other
     * Generator class (by class or by its registered name) is the plugin's own: its chunks are made in
     * the plugins' generator process (emberstone\GenWorker).
     */
    public function generateLevel($name, $seed = null, $generator = null, $options = []) {
        $name = (string) $name;
        if ($name === '' || $this->isLevelGenerated($name)) return false;
        $seed = ($seed === null ? mt_rand() : (int) $seed) & 0x7fffffff;
        $class = is_string($generator) && $generator !== '' && !class_exists($generator) ? \pocketmine\level\generator\Generator::getGenerator($generator) : $generator;
        if (is_string($generator) && strtolower($generator) === 'void') $kind = 3;
        elseif (!is_string($class) || $class === '' || is_a($class, \pocketmine\level\generator\Normal::class, true)) $kind = 1;
        elseif (stripos($class, 'flat') !== false && strpos($class, 'pocketmine\\') === 0) $kind = 2;
        elseif (is_subclass_of($class, \pocketmine\level\generator\Generator::class)) $kind = 4;
        else $kind = stripos((string) $generator, 'flat') !== false ? 2 : 1;
        $settings = is_array($options) ? $options : [];
        if ($kind === 4) \emberstone\GenWorker::start($class);   /* its first chunks are coming */
        if ((int) (Bridge::ask('loadworld', $name, 1, $seed, $kind, $kind === 4 ? ltrim($class, '\\') : '', $kind === 4 ? json_encode($settings) : '')[0] ?? -1) < 0) return false;
        $level = $this->ncLevel($name);
        if ($kind === 4 && ($sp = \emberstone\GenWorker::spawnOf($class, $seed, $settings)) !== null)
            Bridge::act('setspawn', '@' . $name, $sp[0], $sp[1], $sp[2]);
        if (class_exists(\pocketmine\event\level\LevelInitEvent::class)) $this->pluginManager->callEvent(new \pocketmine\event\level\LevelInitEvent($level));
        $this->ncLevelLoaded($level);
        return true;
    }
    /** /world create <folder> <seed> <generator> with a plugin's generator: "1" made, "0" failed, "-1" no such generator */
    public function ncGenerate(string $folder, int $seed, string $generator): string {
        if (!in_array(strtolower($generator), \pocketmine\level\generator\Generator::getGeneratorList(), true)) return '-1';
        return $this->generateLevel($folder, $seed, $generator) ? '1' : '0';
    }
    private function ncLevelLoaded(Level $level) {
        if (class_exists(\pocketmine\event\level\LevelLoadEvent::class)) $this->pluginManager->callEvent(new \pocketmine\event\level\LevelLoadEvent($level));
    }
    /** players in it go to the main world's spawn; then it is saved and closed (a moment later) */
    public function unloadLevel($level, $forceUnload = false) {
        $level = $this->getLevelByName($level);
        if (!$level instanceof Level || $level === $this->level) return false;
        $ev = new \pocketmine\event\level\LevelUnloadEvent($level);
        $this->pluginManager->callEvent($ev);
        if ($ev->isCancelled() && !$forceUnload) return false;
        if ((Bridge::ask('unloadworld', $level->getFolderName())[0] ?? '0') !== '1') return false;
        unset($this->ncLevels[strtolower($level->getFolderName())]);
        return true;
    }

    public function shutdown() { Bridge::act('run', '', 'stop'); }
    public function forceShutdown() { $this->shutdown(); }
    public function reload() { Bridge::act('run', '', 'reload'); }
}
