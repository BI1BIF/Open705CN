/* Owner LAN builds only. A reply identifies a transport peer, never a signer.
 * Discovery sends no serial, region, credentials or current firmware version. */
#define LAN_PORT 17051
static uint32_t lan_peer, lan_nonce;
static uint8_t lan_query[12];
static int lan_private(uint32_t ip)
{
    return ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8;
}
static int lan_valid(uint32_t peer)
{
    uint32_t me=wli_ip(), mask=wli_mask(), hosts=~mask;
    return lan_private(me) && lan_private(peer) && hosts>=3 && hosts<=0xffffff &&
           !(hosts&(hosts+1)) && !((peer^me)&mask) && peer!=me &&
           (peer&hosts) && (peer&hosts)!=hosts;
}
static void lan_find(uint32_t now)
{
    uint32_t from=0;
    uint16_t port=0;
    uint8_t reply[16];
    if (!H.t) {
        uint32_t nonce=now+(++lan_nonce)*2654435761u;
        lan_peer=0;
        memcpy(lan_query,"O705LAN?",8);
        memcpy(lan_query+8,&nonce,4);
        H.t=ms_stamp_of(now);
        if (!lan_private(wli_ip()) || ~wli_mask()>0xffffff || ~wli_mask()<3 ||
            (H.sd=wli_udp_open())<0) h_fail("LAN socket",1);
        return;
    }
    uint32_t elapsed=now-H.t;
    if (elapsed>=6000u) { h_fail("LAN not found",1); return; }
    if (H.dns_try<5 && elapsed>=H.dns_try*1000u && wli_send_room()) {
        uint32_t dst=H.dns_try&1 ? 0xffffffffu : wli_ip()|~wli_mask();
        H.dns_try++;
        (void)wli_sendto(H.sd,lan_query,sizeof lan_query,dst,LAN_PORT);
        return;
    }
    int n=wli_recvfrom(H.sd,reply,sizeof reply,&from,&port);
    if (n==WLI_E_AGAIN) return;
    if (n<0) { h_fail("LAN discovery",1); return; }
    if (n!=12 || port!=LAN_PORT || !lan_valid(from) || memcmp(reply,"O705LAN!",8) ||
        memcmp(reply+8,lan_query+8,4)) return;
    h_close();
    H.ip=lan_peer=from;
    H.t=0;
    H.st=H_CONN;
}
