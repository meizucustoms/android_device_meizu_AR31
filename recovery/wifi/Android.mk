#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

LOCAL_PATH := $(call my-dir)

# Vendor Wi-Fi blobs need in recovery that are built from source without a recovery variant
RECOVERY_WIFI_LIBS := libcld80211.so libjson.so

define recovery-wifi-lib
include $$(CLEAR_VARS)
LOCAL_MODULE := recovery_wifi_$(basename $(1))
LOCAL_MODULE_CLASS := ETC
LOCAL_MODULE_PATH := $$(TARGET_RECOVERY_ROOT_OUT)/system/lib64
LOCAL_MODULE_STEM := $(1)
LOCAL_PREBUILT_MODULE_FILE := $$(TARGET_OUT_VENDOR)/lib64/$(1)
include $$(BUILD_PREBUILT)
endef

$(foreach lib,$(RECOVERY_WIFI_LIBS),$(eval $(call recovery-wifi-lib,$(lib))))

include $(CLEAR_VARS)
LOCAL_MODULE := recovery_wifi_libs
LOCAL_REQUIRED_MODULES := $(foreach lib,$(RECOVERY_WIFI_LIBS),recovery_wifi_$(basename $(lib)))
include $(BUILD_PHONY_PACKAGE)
