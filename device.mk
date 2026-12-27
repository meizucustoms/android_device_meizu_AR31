#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

$(call inherit-product, $(SRC_TARGET_DIR)/product/non_ab_device.mk)

# Audio
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/audio/mixer_paths_tavil.xml:$(TARGET_COPY_OUT_VENDOR)/etc/mixer_paths_tavil.xml

# Overlays
DEVICE_PACKAGE_OVERLAYS += \
    $(LOCAL_PATH)/overlay

PRODUCT_PACKAGES += \
    WifiOverlayAR31

# eSIM
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.telephony.euicc.xml:$(TARGET_COPY_OUT_PRODUCT)/etc/permissions/android.hardware.telephony.euicc.xml

PRODUCT_PACKAGES += \
    OpenEUICC

# Recovery
PRODUCT_PACKAGES += \
    recovery_dhcpc \
    recovery_wifi_libs \
    recovery_wpa_supplicant

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/recovery/wifi/init.recovery.wifi.rc:$(TARGET_COPY_OUT_RECOVERY)/root/system/etc/init/init.recovery.wifi.rc \
    $(LOCAL_PATH)/recovery/wifi/init.recovery.wifi.sh:$(TARGET_COPY_OUT_RECOVERY)/root/system/bin/init.recovery.wifi.sh \
    device/meizu/sdm845-common/wifi/WCNSS_qcom_cfg.ini:$(TARGET_COPY_OUT_RECOVERY)/root/system/etc/firmware/wlan/qca_cld/WCNSS_qcom_cfg.ini

# Inherit from the proprietary version
$(call inherit-product, vendor/meizu/AR31/AR31-vendor.mk)

# Inherit from sdm845-common
$(call inherit-product, device/meizu/sdm845-common/sdm845.mk)
