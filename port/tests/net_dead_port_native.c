/* A host that sent to a port nobody has open any more, and a player who joins right after. */
#include <stdio.h>
#define ENET_NO_PRAGMA_LINK 1
#include "external/enet.h"

#define SENT 600   /* a dead player's: ten seconds at one a frame */

static int failed(const char *what)
{
	printf("FAIL %s: not to be had\n", what);
	return 2;
}

int main(void)
{
	ENetAddress at, dead;
	ENetBuffer buffer = { .data = "x", .dataLength = 1 };
	ENetHost *host, *player, *gone;
	ENetEvent event;
	int frames = 0, in = 0;

	if (enet_initialize() != 0) return failed("the start");
	enet_address_set_ip(&at, "127.0.0.1");   /* the loopback alone: Windows' firewall asks nothing */
	at.port = 0;
	host = enet_host_create(&at, 4, 2, 0, 0, 0);
	gone = enet_host_create(&at, 1, 2, 0, 0, 0);
	if (!host || !gone || enet_socket_get_address(gone->socket, &dead) < 0) return failed("the two hosts");
	enet_host_destroy(gone);
	for (int i = 0; i < SENT; i++) enet_socket_send(host->socket, &dead, &buffer, 1);

	enet_socket_get_address(host->socket, &at);
	player = enet_host_create(NULL, 1, 2, 0, 0, 0);
	if (!player || !enet_host_connect(player, &at, 2, 0)) return failed("the player");
	while (!in && frames < 2 * SENT) {   /* both games a frame each, as they poll */
		frames++;
		while (enet_host_service(player, &event, 1) > 0) if (event.type == ENET_EVENT_TYPE_CONNECT) in = 1;
		while (enet_host_service(host, &event, 0) > 0) { }
	}
	printf("%s a player who joins after %d datagrams to a closed port is in after %d frames\n",
	       in && frames <= 30 ? "PASS" : "FAIL", SENT, frames);
	return !(in && frames <= 30);
}
