import sys
R=sys.argv[1]
def sub(p, prs):
    s=open(R+p,encoding='utf-8',newline='').read().replace('\r\n','\n')
    for a,b in prs:
        assert s.count(a)==1,(p,a[:60],s.count(a)); s=s.replace(a,b)
    open(R+p,'w',encoding='utf-8',newline='').write(s)
sub('/firmware/drivers/bcm43362/bcm_drv.c',[
 ('S_DOWN, S_OFF_AFTER, ','S_DOWN, S_OFF_AFTER, S_CHANS, '),
 ('static uint8_t next_config(','uint32_t g_chans[18];\nstatic uint8_t next_config('),
 ('#define REQ_MAX         76u ','#define REQ_MAX         1024u '),
 ('case S_PASSIVE:    start_cmd(d, S_ESCAN); break;','case S_PASSIVE:    start_cmd(d, S_CHANS); break;'),
 ("if ((c == S_OFF_BEFORE || c == S_ON","if (c == S_OFF_BEFORE) g_chans[17] = rd32(rx->data);\n    if ((c == S_ON"),
 ('    case S_DOWN:     r->cmd = 3u;','    case S_CHANS:    r->cmd = 217u; r->set = 0u; r->data_len = 1024u; wr32(p, 64u); break;\n    case S_DOWN:     r->cmd = 3u;'),
 ('''static void on_scan_answer(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
''','''static void on_scan_answer(bcm_drv_t *d, uint8_t c, const bcm_rx_t *rx)
{
    if (c == S_CHANS) {
        uint32_t i;
        g_chans[16] = rx->status;
        for (i = 0u; rx->status == 0u && i < 16u && i * 4u + 4u <= rx->data_len; i++) g_chans[i] = rd32(rx->data + i * 4u);
        start_cmd(d, S_ESCAN);
        return;
    }
'''),
])
sub('/firmware/app/phase2/phase2_main.cpp',[
 ('    sys_netapp_init(&g_app, &ports);\n}\n','    diag_run(ports.flash);\n}\n'),
 ('#include "sys_netapp.h"\n','#include "sys_netapp.h"\n#include <string.h>\n#include "config_store.h"\n#include "sys_sha256.h"\nextern uint32_t g_chans[18];\n'),
 ('void net_port_start()\n','#include "diag.inc"\nvoid net_port_start()\n'),
])
sub('/firmware/app/config/edge_version.h',[('"0.8.0"','"0.8.0-pruefung"')])
