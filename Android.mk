LOCAL_PATH := $(call my-dir)

ifeq ($(TARGET_BOARD_PLATFORM), mrvl)
ifeq ($(TARGET_SOC), pxa1088)

pxa1088_dirs := \
    hwcomposer \
    gpu-engine \
    libMarvellWireless \
    MarvellWirelessDaemon

include $(call all-named-subdir-makefiles,$(pxa1088_dirs))

endif
endif



ifneq ($(BOARD_HAVE_BLUETOOTH_MRVL),)
	include hardware/marvell/libbt-vendor/Android.mk
endif
