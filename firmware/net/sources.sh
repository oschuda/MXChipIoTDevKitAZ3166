# firmware/net/sources.sh - Quellen und Suchpfade des Netzbetriebs, zum Einlesen (". sources.sh") nach ROOT=<Repo>.
# Eine Stelle fuer Host-Tests und Groessenmessung. lwIP selbst wird ohne -Wextra und -Werror uebersetzt.
_l="$ROOT/firmware/third_party/lwip/src"
NET_INC="-I$ROOT/firmware/net -I$_l/include -I$ROOT/firmware/app/config -I$ROOT/firmware/app/phase2 -I$ROOT/firmware/drivers/bcm43362 -I$ROOT/firmware/sys"
NET_SRC="$ROOT/firmware/net/ip_port.c $ROOT/firmware/net/edge_net.c $ROOT/firmware/net/modbus_tcp.c"
APP_SRC="$ROOT/firmware/app/config/edge_config.c $ROOT/firmware/app/phase2/net_step.c $ROOT/firmware/app/phase2/wifi_step.c $ROOT/firmware/app/phase2/mqtt_step.c $ROOT/firmware/app/phase2/discovery.c $ROOT/firmware/app/phase2/led_ctl.c $ROOT/firmware/app/phase2/modbus_pdu.c $ROOT/firmware/app/phase2/restart_ctl.c $ROOT/firmware/app/phase2/txp_ctl.c $ROOT/firmware/drivers/bcm43362/bcm_drv.c $ROOT/firmware/drivers/bcm43362/bcm_frame.c $ROOT/firmware/drivers/bcm43362/wpa2.c $ROOT/firmware/sys/sys_sha1.c $ROOT/firmware/sys/sys_aes.c"
LWIP_SRC="$_l/netif/ethernet.c $_l/apps/mqtt/mqtt.c"
for _f in def dns inet_chksum init ip mem memp netif pbuf stats tcp tcp_in tcp_out timeouts udp ipv4/dhcp ipv4/etharp ipv4/icmp ipv4/ip4 ipv4/ip4_addr \
    ipv6/ethip6 ipv6/icmp6 ipv6/ip6 ipv6/ip6_addr ipv6/mld6 ipv6/nd6; do
    LWIP_SRC="$LWIP_SRC $_l/core/$_f.c"
done
