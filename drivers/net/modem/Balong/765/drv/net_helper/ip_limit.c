#include <linux/sched.h>
#include <uapi/linux/ip.h>
#include <uapi/linux/in.h>
#include "bsp_net_helper.h"

#define DEFAULT_PROTECT_TIME    1

void bsp_ip_limit_init(struct ip_limit_cfg* cfg, unsigned int limit)
{
    cfg->local_jiffies = jiffies;
    cfg->limit = limit;
    cfg->rx_cnt = 0;
    cfg->period = DEFAULT_PROTECT_TIME;
    cfg->drop_cnt = 0;
    cfg->in_cnt = 0;
    cfg->clear_cnt = 0;
    cfg->check_cnt = 0;
    cfg->helper_ip_cnt = 0;
    cfg->helper_udp_cnt = 0;
    cfg->helper_icmp_cnt = 0;
    cfg->helper_not_ip = 0;
    cfg->helper_not_care = 0;
    cfg->helper_not_ipv4 = 0;
}

volatile unsigned int hlp_pkt_print = 0;
void hlp_pr_set(unsigned int on);
void hlp_pr_set(unsigned int on)
{
    hlp_pkt_print = on;
}

int bsp_ip_limit(struct ip_limit_cfg* cfg, struct iphdr *ip)
{
    cfg->in_cnt++;

    if(hlp_pkt_print) {
        pr_info("ip->protocol:%x  %x",ip->protocol, IPPROTO_UDP);
        pr_info("\n");
        hlp_pkt_print = 0;
    }

    if(ip->version != IPVERSION){
        cfg->helper_not_ipv4++;
        return 0;
    }

    if(ip->protocol == IPPROTO_UDP) {
        cfg->helper_udp_cnt++;
    } else if(ip->protocol == IPPROTO_ICMP) {
        cfg->helper_icmp_cnt++;
    } else {
        cfg->helper_not_care++;
    }

    /* calc time is over */
    if (time_after_eq(jiffies, cfg->local_jiffies + cfg->period)) {
        cfg->local_jiffies = jiffies;
        cfg->rx_cnt = 0;
        cfg->helper_udp_cnt = 0;
        cfg->helper_icmp_cnt = 0;
        cfg->clear_cnt++;
    }

    if(cfg->helper_udp_cnt>cfg->limit)
        return 1;
    if(cfg->helper_icmp_cnt>cfg->limit)
        return 1;

    return 0;
}

int bsp_eth_limit(struct ip_limit_cfg* cfg, unsigned char* data);
int bsp_eth_limit(struct ip_limit_cfg* cfg, unsigned char* data)
{
    struct iphdr *ip;
    struct ethhdr *ethhd;
    unsigned int i;

    cfg->in_cnt++;

    ip = (struct iphdr *)(data + ETH_HLEN);
    ethhd = (struct ethhdr *)data;

    if(hlp_pkt_print) {
        for(i=0; i<sizeof(struct iphdr)+sizeof(struct ethhdr); i++) {
            pr_info("%x\t", data[i]);
        }
        pr_info("ethhd->proto:%x  %x",ethhd->h_proto, htons(ETH_P_IP));
        pr_info("ip->protocol:%x  %x",ip->protocol, IPPROTO_UDP);
        pr_info("\n");
        hlp_pkt_print = 0;
    }

    if (htons(ETH_P_IP) != ethhd->h_proto) {
        cfg->helper_not_ip++;
        return 0;
    }
    cfg->helper_ip_cnt++;

    return bsp_ip_limit(cfg, ip);
}

void bsp_ip_limit_show(struct ip_limit_cfg* cfg)
{
    pr_info("local_jiffies: %lx\n", cfg->local_jiffies);
    pr_info("limit: %x\n", cfg->limit);
    pr_info("rx_cnt: %x\n", cfg->rx_cnt);
    pr_info("period: %x\n", cfg->period);
    pr_info("drop_cnt: %x\n", cfg->drop_cnt);
    pr_info("in_cnt: %x\n", cfg->in_cnt);
    pr_info("clear_cnt: %x\n", cfg->clear_cnt);
    pr_info("check_cnt: %x\n", cfg->check_cnt);
    pr_info("helper_ip_cnt: %x\n", cfg->helper_ip_cnt);
    pr_info("helper_udp_cnt: %x\n", cfg->helper_udp_cnt);
    pr_info("helper_icmp_cnt: %x\n", cfg->helper_icmp_cnt);
    pr_info("helper_not_care:%x\n", cfg->helper_not_care);
    pr_info("helper_not_ipv4:%x\n", cfg->helper_not_ipv4);
}
