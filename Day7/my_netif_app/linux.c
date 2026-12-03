#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <unistd.h>

int main(void)
{
    int sock;
    struct ifreq ifr;

    sock = socket(AF_INET, SOCK_DGRAM, 0);

    if (sock < 0) {
        perror("socket");
        return 1;
    }

    memset(&ifr, 0, sizeof(ifr));

    /* Replace eth0 with your network interface name */
    strncpy(ifr.ifr_name, "eth0", IFNAMSIZ - 1);

    if (ioctl(sock, SIOCGIFADDR, &ifr) < 0) {
        perror("ioctl");
        close(sock);
        return 1;
    }

    struct sockaddr_in *ip =
        (struct sockaddr_in *)&ifr.ifr_addr;

    printf("IPv4 address: %s\n", inet_ntoa(ip->sin_addr));

    close(sock);

    return 0;
}
