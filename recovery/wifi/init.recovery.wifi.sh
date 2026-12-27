#!/system/bin/sh
#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#
# Brings Wi-Fi up in recovery mode and enables adb over network
#
#   (no argument)  at boot, joins network in /cache/recovery/wifi.conf,
#                  a wpa_supplicant network block, if there is one
#   up             for Wi-Fi menu, starts WLAN without a network
#   dhcp           for Wi-Fi menu, gets an address once joined
#   modem          boots modem by holding its subsystem node open

if [ "$1" = modem ]; then
    exec 3</dev/subsys_modem
    while true; do
        sleep 3600
    done
fi

# init gives services umask 077, services do not run as root
umask 022

exec >>/tmp/recovery-wifi.log 2>&1
log() {
    echo "recovery-wifi: $*"
    echo "recovery-wifi: $*" > /dev/kmsg
}

wait_for() {  # <seconds> <command...>
    local i=0 max=$1
    shift
    until "$@"; do
        i=$((i + 1))
        [ $i -gt $max ] && return 1
        sleep 1
    done
}

WIFI=/tmp/wifi
CONF=$WIFI/network.conf
mkdir -p -m 0711 $WIFI

dhcp() {
    rm -f $WIFI/ip
    /system/bin/recovery_dhcpc wlan0 > $WIFI/ip.new || return 1
    # Pass adb authorization
    setprop ro.adb.secure.recovery 0
    setprop ctl.restart adbd
    mv $WIFI/ip.new $WIFI/ip
    log "adb on $(cat $WIFI/ip)"
}

case "$1" in
    dhcp)
        dhcp
        exit
        ;;
    up)
        [ "$(getprop init.svc.vendor.recovery.wpa_supplicant)" = running ] && exit 0
        ;;
    *)
        # Mounting /cache while recovery checks it makes check fail
        started() { grep -q 'Starting recovery' /tmp/recovery.log 2>/dev/null; }
        wait_for 30 started
        mkdir -p $WIFI/cache
        if mount -t ext4 -o ro,nosuid,nodev /dev/block/bootdevice/by-name/cache $WIFI/cache; then
            [ -f $WIFI/cache/recovery/wifi.conf ] &&
                (umask 077; cp $WIFI/cache/recovery/wifi.conf $CONF)
            umount $WIFI/cache
        fi
        [ -f $CONF ] || exit 0
        ;;
esac

mkdir -p /mnt/vendor/persist /vendor/firmware_mnt
mountpoint -q /mnt/vendor/persist ||
    mount -t ext4 -o ro,nosuid,nodev /dev/block/bootdevice/by-name/persist /mnt/vendor/persist
mountpoint -q /vendor/firmware_mnt ||
    mount -t vfat -o ro,shortname=lower,uid=1000,gid=1000,dmask=227,fmask=337,context=u:object_r:firmware_file:s0 \
        /dev/block/bootdevice/by-name/modem /vendor/firmware_mnt

# Paths /vendor provides for tftp_server and wi-fi driver
RFS=/vendor/rfs/msm/mpss
mkdir -p $RFS/readonly
ln -sf /vendor/firmware_mnt $RFS/readonly/firmware
ln -sf /mnt/vendor/persist/rfs/msm/mpss $RFS/readwrite
ln -sf /mnt/vendor/persist/rfs/shared $RFS/shared
ln -sf /mnt/vendor/persist/hlos_rfs/shared $RFS/hlos
ln -sf /mnt/vendor/persist/wlan_mac.bin /etc/firmware/wlan/qca_cld/wlan_mac.bin

setprop ctl.start vendor.recovery.irsc_util
irsc_done() { [ "$(getprop init.svc.vendor.recovery.irsc_util)" = stopped ]; }
wait_for 10 irsc_done
echo 1 > /dev/ipa
for s in qrtr-ns pd_mapper rmt_storage tftp_server vndservicemanager cnss-daemon; do
    setprop ctl.start vendor.recovery.$s
done
sleep 2
setprop ctl.start vendor.recovery.modem

fw_ready() { dmesg | grep -q 'icnss: WLAN FW is ready'; }
wait_for 60 fw_ready || { log "no WLAN firmware"; exit 1; }
echo ON > /dev/wlan
wait_for 30 [ -d /sys/class/net/wlan0 ] || { log "no wlan0"; exit 1; }
ifconfig wlan0 up

# wpa_supplicant drops to wifi user
mkdir -p $WIFI/sockets
(umask 077
{
    echo "ctrl_interface=$WIFI/sockets"
    echo "update_config=0"
    [ -f $CONF ] && cat $CONF
} > $WIFI/wpa_supplicant.conf)
chown wifi:wifi $WIFI/wpa_supplicant.conf $WIFI/sockets
setprop ctl.start vendor.recovery.wpa_supplicant

[ "$1" = up ] && exit 0

joined() { [ "$(cat /sys/class/net/wlan0/operstate)" = up ]; }
wait_for 60 joined || { log "not joined"; exit 1; }
dhcp
