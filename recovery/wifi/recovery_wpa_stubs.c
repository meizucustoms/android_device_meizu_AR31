/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include <openssl/evp.h>

struct wpabuf;

ssize_t keystore_get(const char* key, size_t length, uint8_t** value) {
    (void)key;
    (void)length;
    (void)value;
    return -1;
}

EVP_PKEY* EVP_PKEY_from_keystore(const char* key_id) {
    (void)key_id;
    return NULL;
}

int wpa_driver_nl80211_driver_cmd(void* priv, char* cmd, char* buf, size_t buf_len) {
    (void)priv;
    (void)cmd;
    (void)buf;
    (void)buf_len;
    return -1;
}

int wpa_driver_set_p2p_noa(void* priv, uint8_t count, int start, int duration) {
    (void)priv;
    (void)count;
    (void)start;
    (void)duration;
    return -1;
}

int wpa_driver_get_p2p_noa(void* priv, uint8_t* buf, size_t len) {
    (void)priv;
    (void)buf;
    (void)len;
    return -1;
}

int wpa_driver_set_p2p_ps(void* priv, int legacy_ps, int opp_ps, int ctwindow) {
    (void)priv;
    (void)legacy_ps;
    (void)opp_ps;
    (void)ctwindow;
    return -1;
}

int wpa_driver_set_ap_wps_p2p_ie(void* priv, const struct wpabuf* beacon,
                                 const struct wpabuf* proberesp, const struct wpabuf* assocresp) {
    (void)priv;
    (void)beacon;
    (void)proberesp;
    (void)assocresp;
    return -1;
}
