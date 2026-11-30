# Steam lobbies (Spacewar development build)

Steam now supplies matchmaking and reliable peer connections. No website, domain, directory server or DirectoryURL setting is used. Existing direct-IP connections remain available.

Keep Steam running and signed in on each PC. Each player needs a different Steam account. This development integration uses Valve's Spacewar App ID 480, so Steam can show Spacewar while the game runs. Both PCs need the exact same updated executable and companion files.

## Host

Leave Use Steam checked in Host Online. Enable Public Steam lobby to appear in Steam Matches worldwide. With Public off, the lobby is friends-only and absent from public searches; people joining privately must be Steam friends with the host. Create the room and share the steam: lobby code displayed in the host address field. The host's public/private switch updates the live room. Start Game locks further joins.

## Join

Open Steam Matches and optionally filter by map and match size (2, 3 or 4 total player slots). Either filter can remain unrestricted, and changing a filter refreshes the search. Results show the host Steam account name alongside their game profile, map and occupied/total slots. Select a matching room and choose Join selected. Choose your profile/faction and Connect. For a private room, paste the host's steam: code into Host IP or steam: lobby code, then Connect; the separate direct-IP session code is unnecessary for Steam joins.

The adapter uses SteamNetworkingSockets P2P with Valve relay access, and stays alive while the game changes from board to combat and back. No gameplay bytes are sent through a website. Steam membership and the session/build handshake both restrict incoming relay connections. Connections can be direct or relayed as selected by Steam; internet relay use still needs verification with two separate PCs/accounts.

Uncheck Use Steam to host over the existing direct-IP path. Direct IP retains its usual port/firewall requirements. Join Online accepts either IPv4 or a steam: code.

## Packaging and building

Ship WrathSteam.exe, steam_api64.dll and steam_appid.txt beside Wrath Unleashed.exe. Keep the helper without a console window. The source uses the downloaded official SDK via the STEAMWORKS_SDK CMake path; the full SDK is not copied into the game. Spacewar 480 is for development/testing; a proper Steam release should use its own App ID. The SDK download itself remains untouched.
