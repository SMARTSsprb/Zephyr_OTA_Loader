#ifndef ZEPHYR_OTA_LOADER_BLUETOOTH_H
#define ZEPHYR_OTA_LOADER_BLUETOOTH_H

/**
 * @brief Initialize BLE stack with an isolated OTA static address and start
 *        advertising the MCUmgr SMP service as CONFIG_BT_DEVICE_NAME ("Manikin_OTA").
 *
 * @return 0 on success, negative errno otherwise.
 */
int ota_bt_start(void);

#endif /* ZEPHYR_OTA_LOADER_BLUETOOTH_H */

