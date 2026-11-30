Configured Application ID: **1561184657532526734**. The game connected successfully to desktop Discord during the latest test. Restart the game with Discord open and activity sharing enabled.

# Discord game display

You do not need to open Discord to build or run this port. To show it now, run the game, open desktop Discord, go to User Settings > Registered Games, and add the running Wrath Unleashed window if Discord has not detected it. Enable activity sharing in your Discord settings. The executable now contains the product/file name "Wrath Unleashed".

For the optional Rich Presence connection:

1. Open https://discord.com/developers/applications and create an application named **Wrath Unleashed**.
2. In General Information, copy its **Application ID** (also called Client ID).
3. In this project's `settings.ini`, put that number after `ApplicationId=` under `[Discord]`.
4. Restart the game with desktop Discord running and activity sharing enabled.

Only the public Application ID is needed. No bot, secret, account token, or account login is requested by the game. Leave the ID empty to disable the connection. It reports “Playing Wrath Unleashed” and does not publish IP addresses, session codes, profiles, or chat messages. The connection belongs to the persistent window, so map loads keep the same activity.

The private mock IPC test passed handshake, activity, ping/pong and clearing on exit. Real-account display remains unverified until an Application ID is configured.

Official references: [Discord RPC](https://github.com/discord/discord-api-docs/blob/main/developers/topics/rpc.mdx), [finding your Application ID](https://support-dev.discord.com/hc/en-us/articles/360028717192-Where-can-I-find-my-Application-Team-Server-ID), [activity sharing](https://support.discord.com/hc/en-us/articles/7931156448919-Activity-Sharing-on-Discord-FAQ).
