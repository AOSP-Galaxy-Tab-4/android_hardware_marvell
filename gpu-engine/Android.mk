GPU_ENGINE_TOP_PATH := $(call my-dir)

CEU_PATH := $(GPU_ENGINE_TOP_PATH)/ceu

CSC_PATH := $(GPU_ENGINE_TOP_PATH)/csc/source

TEX_PATH := $(GPU_ENGINE_TOP_PATH)/tex/source

VEU_PATH := $(GPU_ENGINE_TOP_PATH)/veu/source

LOCAL_PATH := $(call my-dir)

include $(CEU_PATH)/Android.mk
ifneq ($(TARGET_DEGAS_GALCORE_VERSION),5x)
# Galcore5 supplies matched donor modules instead of mixing legacy wrappers.
include $(CSC_PATH)/Android.mk
include $(TEX_PATH)/Android.mk
endif
#include $(VEU_PATH)/Android.mk
