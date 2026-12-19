<?php
namespace pocketmine\event\player;

use pocketmine\event\Cancellable;
use pocketmine\Player;

class PlayerChatEvent extends PlayerEvent implements Cancellable {
    public static $handlerList = null;
    protected $message;
    protected $format;
    protected $recipients = [];

    public function __construct(Player $player, $message, $format = "chat.type.text", ?array $recipients = null) {
        $this->player = $player;
        $this->message = $message;
        $this->format = $format;
        $this->recipients = $recipients ?? \pocketmine\Server::getInstance()->getOnlinePlayers();
    }

    public function getMessage() { return $this->message; }
    public function setMessage($message) { $this->message = $message; }
    public function setPlayer(Player $player) { $this->player = $player; }
    public function getFormat() { return $this->format; }
    public function setFormat($format) { $this->format = $format; }
    public function getRecipients() { return $this->recipients; }
    public function setRecipients(array $recipients) { $this->recipients = $recipients; }
}
