LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

BDROID_DIR := $(TOP_DIR)system/bt

LOCAL_SRC_FILES := \
        bt_vendor_mrvl.c \
        hardware_mrvl.c

LOCAL_C_INCLUDES += \
        $(BDROID_DIR)/hci/include

LOCAL_SHARED_LIBRARIES := \
        libcutils \
        liblog

ifeq ($(MRVL_WIRELESS_DAEMON_API),true)
LOCAL_CFLAGS += -DMRVL_WIRELESS_DAEMON_API
LOCAL_C_INCLUDES += hardware/marvell/libMarvellWireless
LOCAL_SHARED_LIBRARIES += libMarvellWireless
endif

LOCAL_MODULE := libbt-vendor
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_OWNER := marvell
LOCAL_PROPRIETARY_MODULE := true

include $(BUILD_SHARED_LIBRARY)
