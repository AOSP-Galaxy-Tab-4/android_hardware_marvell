/******************************************************************************
 *
 *  Copyright (C) 2012 Marvell International Ltd.
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at:
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 ******************************************************************************/
#define LOG_TAG "bt_vendor_mrvl"

#include <time.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <termios.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/select.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <pthread.h>
#include <utils/Log.h>

#include "bt_vendor_lib.h"
#ifdef MRVL_WIRELESS_DAEMON_API
#include "marvell_wireless.h"
#endif


/* ioctl command to release the read thread before driver close */
#define MBTCHAR_IOCTL_RELEASE _IO('M', 1)

#define VERSION "M002"


/***********************************************************
 *  Externs
 ***********************************************************
 */
void hw_mrvl_config_start(void);
void hw_mrvl_sco_config(void);

/***********************************************************
 *  Local variables
 ***********************************************************
 */
static const char mchar_port[] = "/dev/mbtchar0";
static int mchar_fd = -1;

/***********************************************************
 *  Global variables
 ***********************************************************
 */
bt_vendor_callbacks_t *vnd_cb;
unsigned char bdaddr[6];

/***********************************************************
 *  Local functions
 ***********************************************************
 */
static int bt_vnd_mrvl_if_init(const bt_vendor_callbacks_t *p_cb,
		unsigned char *local_bdaddr)
{
	ALOGI("Marvell BT Vendor Lib: ver %s", VERSION);
	if (!p_cb || p_cb->size < sizeof(*p_cb) || !local_bdaddr ||
	    !p_cb->fwcfg_cb || !p_cb->scocfg_cb || !p_cb->lpm_cb ||
	    !p_cb->alloc || !p_cb->dealloc || !p_cb->xmit_cb ||
	    !p_cb->epilog_cb)
		return -1;
	vnd_cb = (bt_vendor_callbacks_t *) p_cb;
	memcpy(bdaddr, local_bdaddr, sizeof(bdaddr));
	return 0;
}

static int bt_vnd_mrvl_if_op(bt_vendor_opcode_t opcode, void *param)
{
	int ret = 0;
	int *power_state = NULL;
	int local_st = 0;

	if (!vnd_cb)
		return -1;

	/* ALOGD("opcode = %d", opcode); */
	switch (opcode) {
	case BT_VND_OP_POWER_CTRL:
		if (!param)
			return -1;
		power_state = (int *)param;
		if (BT_VND_PWR_OFF == *power_state) {
			ALOGD("Power off");
#ifdef MRVL_WIRELESS_DAEMON_API
			ret = bluetooth_disable() ? -1 : 0;
#endif
		} else if (BT_VND_PWR_ON == *power_state) {
			ALOGD("Power on");
#ifdef MRVL_WIRELESS_DAEMON_API
			/* The daemon owns module loading and shared SD8887 power.
			 * Never force-reset the combo chip from the Bluetooth HAL.
			 */
			ret = bluetooth_enable() ? -1 : 0;
			if (ret)
				bluetooth_disable();
#endif
		} else {
			ret = -1;
		}
		break;
	case BT_VND_OP_FW_CFG:
		hw_mrvl_config_start();
		break;
	case BT_VND_OP_SCO_CFG:
		hw_mrvl_sco_config();
		break;
	case BT_VND_OP_USERIAL_OPEN:
		if (!param || mchar_fd >= 0)
			return -1;
		for (int i = 0; i < CH_MAX; ++i)
			((int *)param)[i] = -1;
		mchar_fd = open(mchar_port, O_RDWR|O_NOCTTY|O_CLOEXEC);
		if (mchar_fd < 0) {
			ALOGE("Fail to open port %s: %s", mchar_port, strerror(errno));
			ret = -1;
		} else {
			ALOGD("open port %s success", mchar_port);
			for (int i = 0; i < CH_MAX; ++i)
				((int *)param)[i] = mchar_fd;
			ret = 1;
		}
		break;
	case BT_VND_OP_USERIAL_CLOSE:
		if (mchar_fd < 0) {
			break;
		} else {
			/* mbtchar port is blocked on read. Release the port
			 * before we close it.
			 */
			ioctl(mchar_fd, MBTCHAR_IOCTL_RELEASE, &local_st);
			/* Give it sometime before we close the mbtchar */
			usleep(1000);
			ALOGD("close port %s", mchar_port);
			if (close(mchar_fd) < 0) {
				ALOGE("Fail to close port %s", mchar_port);
				ret = -1;
			}
			mchar_fd = -1;
		}
		break;
	case BT_VND_OP_GET_LPM_IDLE_TIMEOUT:
		if (!param)
			return -1;
		/* SDIO power management lives in the driver, not a UART timer. */
		*(uint32_t *)param = 0;
		break;
	case BT_VND_OP_LPM_SET_MODE:
		/* TODO: Enable or disable LPM mode on BT Controller.
		 * ret = xx;
		 */
		if (vnd_cb)
			vnd_cb->lpm_cb(ret);

		break;
	case BT_VND_OP_LPM_WAKE_SET_STATE:
		break;
	case BT_VND_OP_EPILOG:
		if (vnd_cb)
			vnd_cb->epilog_cb(BT_VND_OP_RESULT_SUCCESS);
		break;
	default:
		ret = -1;
		break;
	} /* switch (opcode) */

	return ret;
}

static void bt_vnd_mrvl_if_cleanup(void)
{
	if (mchar_fd >= 0)
		bt_vnd_mrvl_if_op(BT_VND_OP_USERIAL_CLOSE, NULL);
	vnd_cb = NULL;
	memset(bdaddr, 0, sizeof(bdaddr));
}

static void bt_vnd_mrvl_ssr_cleanup(int reason)
{
	(void)reason;
	/* Close our transport only; Wi-Fi may still own the shared radio. */
	bt_vnd_mrvl_if_cleanup();
}

const bt_vendor_interface_t BLUETOOTH_VENDOR_LIB_INTERFACE = {
	.size = sizeof(bt_vendor_interface_t),
	.init = bt_vnd_mrvl_if_init,
	.op = bt_vnd_mrvl_if_op,
	.cleanup = bt_vnd_mrvl_if_cleanup,
	.ssr_cleanup = bt_vnd_mrvl_ssr_cleanup,
};
