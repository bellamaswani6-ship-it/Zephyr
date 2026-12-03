#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_config.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/sys/printk.h>
#include <zephyr/posix/arpa/inet.h>
int main(void)
{
    struct net_if *iface;
    struct in_addr *addr;

    iface = net_if_get_default();

    if (iface == NULL) {
        printk("No network interface found\n");
        return 0;
    }

    printk("Initializing network configuration...\n");

    int ret = net_config_init_app(NULL, "My Zephyr Network App");

    printk("Network configuration return value: %d\n", ret);

    addr = net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);

    if (addr != NULL) {
char ip[INET_ADDRSTRLEN];

inet_ntop(AF_INET, addr, ip, sizeof(ip));

printk("IPv4 address: %s\n", ip);
    } else {
        printk("No global IPv4 address found\n");
    }

    return 0;
}
