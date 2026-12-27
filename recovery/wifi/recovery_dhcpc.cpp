/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

// Minimal DHCPv4 client: configures address and default route

#include <arpa/inet.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <android-base/logging.h>
#include <android-base/unique_fd.h>

namespace {

constexpr uint32_t kMagicCookie = 0x63825363;
constexpr int kTries = 5;

enum : uint8_t {
    kDiscover = 1,
    kOffer = 2,
    kRequest = 3,
    kAck = 5,
    kNak = 6,
};

struct __attribute__((packed)) DhcpPacket {
    uint8_t op, htype, hlen, hops;
    uint32_t xid;
    uint16_t secs, flags;
    uint32_t ciaddr, yiaddr, siaddr, giaddr;
    uint8_t chaddr[16];
    uint8_t sname[64];
    uint8_t file[128];
    uint32_t cookie;
    uint8_t options[312];
};

struct Lease {
    uint32_t addr = 0, server = 0, mask = 0, router = 0;
};

bool GetMac(const char* ifname, uint8_t* mac) {
    android::base::unique_fd fd(socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    ifreq ifr = {};
    strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
    if (ioctl(fd, SIOCGIFHWADDR, &ifr) < 0) return false;
    memcpy(mac, ifr.ifr_hwaddr.sa_data, 6);
    return true;
}

size_t BuildPacket(DhcpPacket* p, uint32_t xid, const uint8_t* mac, uint8_t type,
                   const Lease* lease) {
    memset(p, 0, sizeof(*p));
    p->op = 1;
    p->htype = 1;
    p->hlen = 6;
    p->xid = xid;
    // Ask for broadcast replies, interface has no address yet
    p->flags = htons(0x8000);
    memcpy(p->chaddr, mac, 6);
    p->cookie = htonl(kMagicCookie);

    uint8_t* o = p->options;
    *o++ = 53;
    *o++ = 1;
    *o++ = type;
    if (lease) {
        *o++ = 50;
        *o++ = 4;
        memcpy(o, &lease->addr, 4);
        o += 4;
        *o++ = 54;
        *o++ = 4;
        memcpy(o, &lease->server, 4);
        o += 4;
    }
    *o++ = 55;
    *o++ = 2;
    *o++ = 1;  // subnet mask
    *o++ = 3;  // router
    *o++ = 255;
    return reinterpret_cast<uint8_t*>(o) - reinterpret_cast<uint8_t*>(p);
}

int ParseReply(const DhcpPacket& p, size_t len, uint32_t xid, Lease* lease) {
    if (len < offsetof(DhcpPacket, options) || p.op != 2 || p.xid != xid ||
        p.cookie != htonl(kMagicCookie)) {
        return -1;
    }
    int type = -1;
    const uint8_t* o = p.options;
    const uint8_t* end = reinterpret_cast<const uint8_t*>(&p) + len;
    while (o < end && *o != 255) {
        if (*o == 0) {
            o++;
            continue;
        }
        if (o + 2 > end || o + 2 + o[1] > end) break;
        uint8_t code = o[0], olen = o[1];
        const uint8_t* v = o + 2;
        if (code == 53 && olen == 1) type = v[0];
        if (code == 54 && olen == 4) memcpy(&lease->server, v, 4);
        if (code == 1 && olen == 4) memcpy(&lease->mask, v, 4);
        if (code == 3 && olen >= 4) memcpy(&lease->router, v, 4);
        o += 2 + olen;
    }
    lease->addr = p.yiaddr;
    return type;
}

int Exchange(int fd, uint32_t xid, const uint8_t* mac, uint8_t type, int want, Lease* lease) {
    sockaddr_in dst = {};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(67);
    dst.sin_addr.s_addr = INADDR_BROADCAST;

    for (int i = 0; i < kTries; i++) {
        DhcpPacket p;
        size_t len = BuildPacket(&p, xid, mac, type, type == kRequest ? lease : nullptr);
        if (sendto(fd, &p, len, 0, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) < 0) {
            PLOG(ERROR) << "sendto";
            return -1;
        }
        time_t deadline = time(nullptr) + 3;
        while (time(nullptr) < deadline) {
            DhcpPacket r;
            ssize_t n = recv(fd, &r, sizeof(r), 0);
            if (n < 0) break;
            Lease got = *lease;
            int t = ParseReply(r, n, xid, &got);
            if (t == want || t == kNak) {
                *lease = got;
                return t;
            }
        }
    }
    return -1;
}

bool SetAddr(int fd, const char* ifname, unsigned long req, uint32_t addr) {
    ifreq ifr = {};
    strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
    auto* sin = reinterpret_cast<sockaddr_in*>(&ifr.ifr_addr);
    sin->sin_family = AF_INET;
    sin->sin_addr.s_addr = addr;
    return ioctl(fd, req, &ifr) == 0;
}

bool Configure(const char* ifname, const Lease& lease) {
    android::base::unique_fd fd(socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    uint32_t mask = lease.mask ? lease.mask : htonl(0xffffff00);
    if (!SetAddr(fd, ifname, SIOCSIFADDR, lease.addr) ||
        !SetAddr(fd, ifname, SIOCSIFNETMASK, mask)) {
        PLOG(ERROR) << "set address";
        return false;
    }
    if (lease.router) {
        rtentry rt = {};
        auto* gw = reinterpret_cast<sockaddr_in*>(&rt.rt_gateway);
        gw->sin_family = AF_INET;
        gw->sin_addr.s_addr = lease.router;
        reinterpret_cast<sockaddr_in*>(&rt.rt_dst)->sin_family = AF_INET;
        reinterpret_cast<sockaddr_in*>(&rt.rt_genmask)->sin_family = AF_INET;
        rt.rt_flags = RTF_UP | RTF_GATEWAY;
        rt.rt_dev = const_cast<char*>(ifname);
        if (ioctl(fd, SIOCADDRT, &rt) < 0 && errno != EEXIST) PLOG(WARNING) << "default route";
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    android::base::InitLogging(argv, android::base::StderrLogger);
    const char* ifname = argc > 1 ? argv[1] : "wlan0";

    uint8_t mac[6];
    if (!GetMac(ifname, mac)) {
        PLOG(ERROR) << "no interface " << ifname;
        return 1;
    }

    android::base::unique_fd fd(socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, ifname, strlen(ifname) + 1) < 0) {
        PLOG(ERROR) << "SO_BINDTODEVICE";
        return 1;
    }
    timeval tv = {1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    sockaddr_in src = {};
    src.sin_family = AF_INET;
    src.sin_port = htons(68);
    if (bind(fd, reinterpret_cast<sockaddr*>(&src), sizeof(src)) < 0) {
        PLOG(ERROR) << "bind";
        return 1;
    }

    srandom(time(nullptr) ^ getpid());
    uint32_t xid = random();
    Lease lease;
    if (Exchange(fd, xid, mac, kDiscover, kOffer, &lease) != kOffer) {
        LOG(ERROR) << "no DHCP offer";
        return 1;
    }
    if (Exchange(fd, xid, mac, kRequest, kAck, &lease) != kAck) {
        LOG(ERROR) << "no DHCP ack";
        return 1;
    }
    if (!Configure(ifname, lease)) return 1;

    char addr[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &lease.addr, addr, sizeof(addr));
    printf("%s\n", addr);
    return 0;
}
