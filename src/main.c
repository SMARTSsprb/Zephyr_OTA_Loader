#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#ifdef CONFIG_RETENTION_BOOT_MODE
#include <zephyr/retention/bootmode.h>
#endif

#include "bluetooth.h"

LOG_MODULE_REGISTER(ota_loader, LOG_LEVEL_INF);

int main(void)
{
	LOG_INF("Starting Zephyr Way B OTA Loader (slot1 -> slot0)");

#ifdef CONFIG_RETENTION_BOOT_MODE
	/*
	 * Ensure the bootloader flag is cleared so any manual reset or post-upload
	 * OS Reset boots back into slot0 instead of looping into slot1.
	 */
	(void)bootmode_clear();
#endif

	int err = ota_bt_start();

	if (err != 0) {
		LOG_ERR("OTA Bluetooth startup failed (%d)", err);
		return err;
	}

	while (1) {
		k_sleep(K_FOREVER);
	}
}

