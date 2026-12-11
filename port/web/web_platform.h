#ifndef GEVR_WEB_PLATFORM_H
#define GEVR_WEB_PLATFORM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Persist /data (IDBFS) to browser IndexedDB asynchronously. */
void gevrWebSyncFs(void);

/* Copy text to the browser clipboard (navigator.clipboard.writeText). */
void gevrWebCopyText(const char *text);
void gevrWebSetTitle(const char *title);   /* the tab's title; "" the page's own */

/* Pointer lock & gamepad helpers called by input.c. */
void gevrWebSetPointerLockWant(int want);
void gevrWebPadRumble(const char *name, float amp, unsigned int durationMs);
void gevrWebPadOpened(const char *name);
void gevrWebPadClosed(const char *name);

/* Exported to JS shell: returns 1 while in launcher / title menus (for mobile touch mode). */
int gevrWebMenuMode(void);

/* Exported to JS shell: called after JS writes a dropped ROM into /data/picked.z64. */
void gevrWebOnRomReady(void);

/* Exported to JS shell: set/consume ?join=CODE or ?watch=CODE from page URL. */
void gevrWebSetJoinCode(const char *code);
const char *gevrWebGetJoinCode(void);
void gevrWebClearJoinCode(void);

void gevrWebSetWatchCode(const char *code);
const char *gevrWebGetWatchCode(void);
void gevrWebClearWatchCode(void);

/* WebRTC DataChannel callbacks from rtc-transport.js into web_net_rtc.cpp. */
void gevrWebNetPush(const char *peerId, const uint8_t *data, int len);
void gevrWebNetState(const char *peerId, int state); /* 0=connecting, 1=open, 2=failed/closed */
void gevrWebNetSdp(const char *peerId, const char *sdp, int hasRelay, int hasReflexive);

/* Lobby service async event push from JS fetch/WebSocket into web_services.cpp. */
void gevrWebLobbyPushEvent(const char *line);

/* Milestone 3: Web Spectator binary relay frame push from JS WebSocket. */
void gevrWebSpecPush(const uint8_t *data, int len);

#ifdef __cplusplus
}
#endif

#endif /* GEVR_WEB_PLATFORM_H */
