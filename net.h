#ifndef NET_H
#define NET_H

void net_init(void);
int  net_is_ready(void);
void net_set_connected(int en);
int  net_is_connected(void);
int  net_ping_gateway(void); // Sends real ARP + ICMP Echo to 10.0.2.2, returns RTT in ms or -1

#endif
