#ifndef WRATH_STEAM_IPC_H
#define WRATH_STEAM_IPC_H
int wrath_steam_available(void);
int wrath_steam_request(const char *command,char *reply,unsigned capacity);
#endif
