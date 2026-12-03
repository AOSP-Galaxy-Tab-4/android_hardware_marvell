/*
* (C) Copyright 2010 Marvell International Ltd.
* All Rights Reserved
*
* MARVELL CONFIDENTIAL
* Copyright 2008 ~ 2010 Marvell International Ltd All Rights Reserved.
* The source code contained or described herein and all documents related to
* the source code ("Material") are owned by Marvell International Ltd or its
* suppliers or licensors. Title to the Material remains with Marvell International Ltd
* or its suppliers and licensors. The Material contains trade secrets and
* proprietary and confidential information of Marvell or its suppliers and
* licensors. The Material is protected by worldwide copyright and trade secret
* laws and treaty provisions. No part of the Material may be used, copied,
* reproduced, modified, published, uploaded, posted, transmitted, distributed,
* or disclosed in any way without Marvell's prior express written permission.
*
* No license under any patent, copyright, trade secret or other intellectual
* property right is granted to or conferred upon you by disclosure or delivery
* of the Materials, either expressly, by implication, inducement, estoppel or
* otherwise. Any license under such intellectual property rights must be
* express and approved by Marvell in writing.
*
*/
//#define LOG_NDEBUG 0
#include <stdlib.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <utils/Log.h>
#include <sys/poll.h>
#include <hardware_legacy/uevent.h>
#include "HWCDisplayEventMonitor.h"

#define VSYNC_CTRL_PATH "/sys/class/graphics/fb0/device/vsync"
#define VSYNC_TIMESTAMP_PATH "/sys/class/graphics/fb0/device/vsync_ts"

using namespace android;

HWCDisplayEventMonitor::HWCDisplayEventMonitor(hwc_procs_t * procs)
    : mProcs(procs), mVsyncFd(-1), mVsyncOn(false) {
    mVsyncFd = open(VSYNC_CTRL_PATH, O_WRONLY);
    if( mVsyncFd < 0 ) {
        ALOGE("Open vsync control file %s failed : %s", VSYNC_CTRL_PATH, strerror(errno));
    }
}

HWCDisplayEventMonitor::~HWCDisplayEventMonitor() {
    if( mVsyncFd >= 0 )
        close(mVsyncFd);
}

void HWCDisplayEventMonitor::eventControl(int event, int enabled) {
    if (event != HWC_EVENT_VSYNC) {
        ALOGE("Unsupported HWC event: %d", event);
        return;
    }

    const bool requested = (enabled == 1);
    if (mVsyncOn == requested)
        return;

    if (mVsyncFd < 0) {
        ALOGE("VSync control fd unavailable");
        return;
    }

    const char *value = requested ? "u1" : "u0";
    const ssize_t written = write(mVsyncFd, value, 2);

    if (written != 2) {
        ALOGE("VSync control write failed: result=%zd errno=%d (%s)",
              written, errno, strerror(errno));
        return;
    }

    mVsyncOn = requested;
}


void HWCDisplayEventMonitor::onFirstRef() {
    run("Display event monitor", PRIORITY_URGENT_DISPLAY);
}

bool HWCDisplayEventMonitor::threadLoop() {
    const int fd = open(VSYNC_TIMESTAMP_PATH, O_RDONLY);

    if (fd < 0) {
        ALOGE("VSync timestamp open failed: %s", strerror(errno));
        return false;
    }

    struct pollfd pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.fd = fd;
    pfd.events = POLLPRI | POLLERR;

    char buffer[64];
    uint64_t lastTimestamp = 0;

    /*
     * Read once before polling to establish the initial
     * sysfs_notify event state.
     */
    lseek(fd, 0, SEEK_SET);
    memset(buffer, 0, sizeof(buffer));
    ssize_t length = read(fd, buffer, sizeof(buffer) - 1);

    if (length > 0) {
        buffer[length] = '\0';
        lastTimestamp = strtoull(buffer, NULL, 16);
    } else {
        ALOGE("Initial VSync timestamp read failed: %s",
              length < 0 ? strerror(errno) : "empty attribute");
    }

    ALOGI("DEGAS_VSYNC_FIX: monitor started");

    unsigned int delivered = 0;

    while (!exitPending()) {
        pfd.revents = 0;
        int result = poll(&pfd, 1, 250);

        if (result == 0)
            continue;

        if (result < 0) {
            if (errno == EINTR)
                continue;

            ALOGE("VSync poll failed: %s", strerror(errno));
            break;
        }

        if (pfd.revents & POLLNVAL) {
            ALOGE("VSync poll returned POLLNVAL");
            break;
        }

        if (!(pfd.revents & (POLLPRI | POLLERR)))
            continue;

        if (lseek(fd, 0, SEEK_SET) < 0) {
            ALOGE("VSync timestamp seek failed: %s", strerror(errno));
            continue;
        }

        memset(buffer, 0, sizeof(buffer));
        length = read(fd, buffer, sizeof(buffer) - 1);

        if (length <= 0) {
            ALOGE("VSync timestamp read failed: result=%zd", length);
            continue;
        }

        buffer[length] = '\0';

        char *end = NULL;
        errno = 0;
        uint64_t timestamp = strtoull(buffer, &end, 16);

        if (errno || end == buffer || timestamp == 0)
            continue;

        if (timestamp <= lastTimestamp)
            continue;

        lastTimestamp = timestamp;

        if (mVsyncOn && mProcs && mProcs->vsync) {
            mProcs->vsync(mProcs, 0, timestamp);
            delivered++;

            if (delivered == 1 || delivered % 300 == 0) {
                ALOGI("DEGAS_VSYNC_FIX: callbacks=%u timestamp=%llu",
                      delivered, (unsigned long long)timestamp);
            }
        }
    }

    close(fd);
    return false;
}


void HWCDisplayEventMonitor::_writeToFile(int fd, const char * value, int size) {
    int ret = write(fd, value, size);
    if( ret < 0 ) {
        ALOGE("failed to write value[%s] to fd %d : %s",value, fd, strerror(errno));
    }
}

