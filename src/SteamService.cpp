#include "ISteamService.h"
#include "SteamServiceNull.h"

#ifdef CM_STEAM_BUILD
#include "SteamServiceImpl.h"
static SteamServiceImpl s_steam;
#else
static SteamServiceNull s_steam;
#endif

ISteamService& SteamService() { return s_steam; }
