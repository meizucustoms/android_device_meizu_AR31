#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

# Inherit from AR31 device
$(call inherit-product, device/meizu/AR31/device.mk)

# Inherit some common Lineage stuff.
$(call inherit-product, vendor/lineage/config/common_full_phone.mk)

PRODUCT_NAME := lineage_AR31
PRODUCT_DEVICE := AR31
PRODUCT_BRAND := Meizu
PRODUCT_MODEL := Zero
PRODUCT_MANUFACTURER := Meizu

PRODUCT_SYSTEM_NAME := meizu_zero_CN

BUILD_FINGERPRINT := "Meizu/meizu_zero_CN/zero:8.1.0/OPM1.171019.026/1560414442:user/test-keys"

PRODUCT_BUILD_PROP_OVERRIDES += \
    PRIVATE_BUILD_DESC="meizu_zero_CN-user 8.1.0 OPM1.171019.026 1560414442:user test-keys" \
    TARGET_PRODUCT="AR31"

PRODUCT_GMS_CLIENTID_BASE := android-meizu
