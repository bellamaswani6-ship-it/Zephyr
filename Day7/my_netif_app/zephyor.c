#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_config.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/sys/printk.h>

int main(void)
{
    struct net_if *iface;
    struct net_if_addr *if_addr;

    iface = net_if_get_default();

    if (iface == NULL) {
        printk("No network interface found\n");
        return 0;
    }

    printk("Default network interface found\n");

    int ret = net_config_init_app(NULL, "My Network App");

    printk("Network initialization result: %d\n", ret);

    if_addr = net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);

    if (if_addr != NULL) {
        printk("IPv4 address: %u.%u.%u.%u\n",
               net_ipv4_addr(&if_addr->address.in_addr)->s4_addr[0],
               net_ipv4_addr(&if_addr->address.in_addr)->s4_addr[1],
               net_ipv4_addr(&if_addr->address.in_addr)->s4_addr[2],
               net_ipv4_addr(&if_addr->address.in_addr)->s4_addr[3]);
    } else {
        printk("No global IPv4 address found\n");
    }

    return 0;
}
