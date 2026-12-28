/*
 * A UDP socket on Windows, told not to report other computers' closed ports.
 *
 * Windows answers a datagram sent to a port nobody has open (a game that crashed or was ended) by
 * failing a later receive on the same socket: WSAECONNRESET, one for each datagram sent. ENet takes
 * such a receive for "nothing there" and stops for this frame, so a host that went on sending to a
 * player who was gone took one of thousands of them a frame, and whatever the others sent, a player's
 * way back in too, waited behind them for as long as it had gone on (test_horde_rejoin_down,
 * 2026-12-28; test_net_dead_port.py). Other systems report nothing on such a socket.
 */
#ifndef GEVR_UDP_H
#define GEVR_UDP_H

#ifdef _WIN32
#include <winsock2.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

static inline void gevrUdpNoReset(SOCKET s)
{
	BOOL report = FALSE;
	DWORD got = 0;

	if (s != INVALID_SOCKET) WSAIoctl(s, SIO_UDP_CONNRESET, &report, sizeof(report), NULL, 0, &got, NULL, NULL);
}
#else
#define gevrUdpNoReset(s) ((void)(s))
#endif

#endif
