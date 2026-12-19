# Safety and your own due diligence

Emberstone Server runs Mojang's Minecraft: Pocket Edition 0.11.1 from **your own copy** of the game.
We do not provide the game, and we never link to places to download it.

## What we already do to lower the risk
- **The game is checked against Mojang's signature.** The APK's signed list of files must be Mojang's genuine
  one for 0.11.1 (x86), and every file the server unpacks must match it. A changed copy is refused.
- **The game file is checked again on every start.** If it was changed after unpacking, it isn't used.
- **Phone (ARM) builds and other versions are refused** with a clear message.
- **Plugins run separately from the game:** Lua plugins in a sandbox (only their own folder, no system commands),
  PocketMine plugins in their own PHP process. A broken plugin is logged and can't crash the server.
- **The server checks what players do** (movement, reach, items, packets) instead of trusting their game.
- **Crashes are reported** in crashes/, and the world is saved regularly.

## What we can't do for you
These steps lower the chance of a problem; they can't remove it. Every server owner and every player must
check things for themselves and do their own due diligence:

- **Get the game the right way.** Use a copy of Minecraft PE 0.11.1 that you own. Where your copy comes from,
  and whether you may use it, is your responsibility.
- **Only add plugins you trust.** A plugin can do anything the plugin API allows on your server: read chat,
  change worlds, ban players. Read what a plugin does before you install it, and prefer known authors.
- **Keep backups** of your server folder, especially worlds/ and players/.
- **Think before opening your server to the internet.** Minecraft PE 0.11.1 has no accounts: anyone can join
  with any name. Use the white-list or a login plugin, and only forward the port if you need to.
- **The remote console (enable-rcon) is off by default.** Anyone with rcon.password can run every console
  command, so keep it secret and don't forward the rcon port to the internet. Rcon sends the password and
  commands unencrypted, like every Minecraft rcon.
- **Players:** only join servers you trust, and never use the same password in a login plugin as anywhere else.

Emberstone Server is provided as is, without any warranty. You use it at your own risk.

Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft.
