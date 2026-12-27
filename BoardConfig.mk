#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

include device/meizu/sdm845-common/BoardConfigCommon.mk

DEVICE_PATH := device/meizu/AR31

# Assert
TARGET_OTA_ASSERT_DEVICE := AR31

# Display
TARGET_SCREEN_DENSITY := 400

# Kernel
TARGET_KERNEL_CONFIG += vendor/meizu/AR31.config

# Properties
TARGET_VENDOR_PROP += $(DEVICE_PATH)/vendor.prop

# Recovery
TARGET_RECOVERY_UI_LIB := librecovery_ui_extras

# SEPolicy
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/vendor

# Inherit from the proprietary version
include vendor/meizu/AR31/BoardConfigVendor.mk
