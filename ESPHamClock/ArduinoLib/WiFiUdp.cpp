#include "WiFiUdp.h"
#include "WiFiClient.h"

WiFiUDP::WiFiUDP()
{
	sockfd = -1;
}

WiFiUDP::~WiFiUDP()
{
	stop();
}

bool WiFiUDP::begin(int port)
{
        // create UDP socket
	sockfd = ::socket(AF_INET, SOCK_DGRAM, 0);
	if (sockfd < 0)  {
	    printf ("UDP: socket(): %s\n", strerror(errno));
	    return (false);
	}

        // bind to port from anywhere
        struct sockaddr_in sin;
        memset(&sin, 0, sizeof(sin));
        sin.sin_family = AF_INET;
        sin.sin_port = htons(port);
        sin.sin_addr.s_addr = htonl(INADDR_ANY);
        #ifdef SO_REUSEPORT                                                             // Cygwin does not have it
        int one = 1;
        (void) setsockopt (sockfd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));        // too bad
        #endif
        if (bind(sockfd, (struct sockaddr*)&sin, sizeof(sin)) < 0) {
	    printf ("UDP: bind(%d): %s\n", port, strerror(errno));
            stop();
	    return (false);
	}

        if (debugLevel(DEBUG_NET, 1))
            printf ("UDP: new socket %d port %d\n", sockfd, port);

	return (true);
}

bool WiFiUDP::beginMulticast (IPAddress ifIP, IPAddress mcIP, int port)
{
        // not used
        (void)(ifIP);

        // create UDP socket
	sockfd = ::socket(AF_INET, SOCK_DGRAM, 0);
	if (sockfd < 0)  {
	    printf ("UDP: socket(mcIP): %s\n", strerror(errno));
	    return (false);
	}

        // bind to mcIP
        struct sockaddr_in mcast_group;
        char mca[32];
        snprintf (mca, sizeof(mca), "%u.%u.%u.%u", mcIP[0], mcIP[1], mcIP[2], mcIP[3]);
        memset(&mcast_group, 0, sizeof(mcast_group));
        mcast_group.sin_family = AF_INET;
        mcast_group.sin_port = htons(port);
        mcast_group.sin_addr.s_addr = inet_addr(mca);
        struct sockaddr_in local = mcast_group;
        #ifdef __CYGWIN__
        // Windows can not bind to a multicast address. also share the port with other programs, eg, GridTracker
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        int one = 1;
        (void) setsockopt (sockfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        #endif
        if (bind(sockfd, (struct sockaddr*)&local, sizeof(local)) < 0) {
	    printf ("UDP: bind(mcIP): %s\n", strerror(errno));
            stop();
	    return (false);
	}

        // join mcIP from anywhere
        struct ip_mreq mreq;
        mreq.imr_multiaddr = mcast_group.sin_addr;
        mreq.imr_interface.s_addr = htonl(INADDR_ANY);
        bool joined = setsockopt(sockfd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) == 0;
        #ifdef __CYGWIN__
        // WSJT-X sends only to the loopback interface unless told otherwise, Windows wants that joined too
        mreq.imr_interface.s_addr = htonl(INADDR_LOOPBACK);
        joined = setsockopt(sockfd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) == 0 || joined;
        #endif
        if (!joined) {
	    printf ("UDP: IP_ADD_MEMBERSHIP: %s\n", strerror(errno));
            stop();
	    return (false);
        }

        if (debugLevel(DEBUG_NET, 1))
            printf ("UDP: new multicast socket %d\n", sockfd);

        // ok
        return (true);
}


IPAddress WiFiUDP::remoteIP()
{
        IPAddress rip;
        unsigned a[4];
        char *string = inet_ntoa (remoteip.sin_addr);
        sscanf (string, "%u.%u.%u.%u", &a[0], &a[1], &a[2], &a[3]);
        rip[0] = a[0];
        rip[1] = a[1];
        rip[2] = a[2];
        rip[3] = a[3];
        return (rip);
}


void WiFiUDP::beginPacket (const char *host, int port)
{
        struct sockaddr_storage sa;
        socklen_t sa_len;

        /* lookup host address */
        if (!resolveHost (host, port, &sa, &sa_len)) {
            stop();
            return;
        }

        /* start over if the socket is for the other family: begin() makes an IPv4 one */
        struct sockaddr_storage me;
        socklen_t me_len = sizeof(me);
        if (sockfd >= 0 && getsockname (sockfd, (struct sockaddr *)&me, &me_len) == 0
                                && me.ss_family != sa.ss_family) {
            int lport = me.ss_family == AF_INET ? ntohs (((struct sockaddr_in *)&me)->sin_port)
                                                : ntohs (((struct sockaddr_in6 *)&me)->sin6_port);
            stop();
            sockfd = ::socket (sa.ss_family, SOCK_DGRAM, 0);
            if (sockfd >= 0 && lport > 0) {
                #ifdef SO_REUSEPORT
                int one = 1;
                (void) setsockopt (sockfd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
                #endif
                struct sockaddr_storage bind_sa;
                socklen_t bind_len;
                memset (&bind_sa, 0, sizeof(bind_sa));
                bind_sa.ss_family = sa.ss_family;
                if (sa.ss_family == AF_INET6) {
                    ((struct sockaddr_in6 *)&bind_sa)->sin6_port = htons (lport);
                    ((struct sockaddr_in6 *)&bind_sa)->sin6_addr = in6addr_any;
                    bind_len = sizeof(struct sockaddr_in6);
                } else {
                    ((struct sockaddr_in *)&bind_sa)->sin_port = htons (lport);
                    ((struct sockaddr_in *)&bind_sa)->sin_addr.s_addr = htonl (INADDR_ANY);
                    bind_len = sizeof(struct sockaddr_in);
                }
                if (bind (sockfd, (struct sockaddr *)&bind_sa, bind_len) < 0) {
                    printf ("UDP: bind(%d): %s\n", lport, strerror(errno));
                    stop();
                    return;
                }
            }
        }
        if (sockfd < 0) {
            printf ("UDP: socket(%s,%d): %s\n", host, port, strerror(errno));
            return;
        }

        /* connect */
        if (connect (sockfd, (struct sockaddr *)&sa, sa_len) < 0) {
            printf ("UDP: connect(%s,%d): %s\n", host, port, strerror(errno));
            stop();
        }
}

void WiFiUDP::write (uint8_t *buf, int n)
{
        if (sockfd < 0)
            return;

        // init no
	w_n = 0;

	sendto_n = ::write(sockfd, buf, n);
        if (sendto_n != n) {
	    printf ("UDP: sendto(%d): only sent %d\n", n, sendto_n);
            stop();
	    return;
	}
	if (sendto_n < 0) {
	    printf ("UDP: sendto(%d): %s\n", n, strerror(errno));
            stop();
	    return;
	}

        // save
	w_n = n;
}

bool WiFiUDP::endPacket()
{
	// compare n sent to original count
	return (sendto_n == w_n);
}

int WiFiUDP::parsePacket()
{
        if (sockfd < 0)
            return (0);

	// use select() so we can time out, just using read could hang forever
	struct timeval tv;
	fd_set rset;
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	FD_ZERO (&rset);
	FD_SET (sockfd, &rset);
        if (debugLevel(DEBUG_NET, 1))
            printf ("UDP: checking for pending packet\n");
	int s = ::select (sockfd+1, &rset, NULL, NULL, &tv);
	if (s < 0) {
	    printf ("UDP: select(poll): %s\n", strerror(errno));
            stop();
	    return (0);
	}
	if (s == 0) {
            if (debugLevel(DEBUG_NET, 1))
                printf ("UDP: socket %d read timed out\n", sockfd);
	    return (0);
        }

        socklen_t rlen = sizeof(remoteip);
	r_n = ::recvfrom(sockfd, r_buf, sizeof(r_buf), 0, (struct sockaddr *)&remoteip, &rlen);
        if (debugLevel(DEBUG_NET, 1))
            printf ("UDP: socket %d read %d\n", sockfd, r_n);
	if (r_n < 0) {
	    printf ("UDP: recvfrom(): %s\n", strerror(errno));
            stop();
	    return (0);
	}
	return (r_n);
}

int WiFiUDP::read(uint8_t *buf, int n)
{
	memcpy (buf, r_buf, n > r_n ? r_n : n);
	return (r_n);
}

void WiFiUDP::stop()
{
	if (sockfd >= 0) {
	    ::close (sockfd);
            if (debugLevel(DEBUG_NET, 1))
                printf ("UDP: closing socket %d\n", sockfd);
	    sockfd = -1;
	}
}
