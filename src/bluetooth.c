#include "bluetooth.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/mgmt/mcumgr/transport/smp_bt.h>
#include <esp_mac.h>

LOG_MODULE_DECLARE(ota_loader, LOG_LEVEL_INF);

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static const struct bt_data sd[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, SMP_BT_SVC_UUID_VAL),
};

static struct k_work_delayable s_adv_work;

static void start_advertising(void)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1,
				  ad, ARRAY_SIZE(ad),
				  sd, ARRAY_SIZE(sd));
	if (err && err != -EALREADY) {
		LOG_ERR("Advertising start failed (err %d)", err);
	} else if (!err) {
		LOG_INF("Advertising as \"%s\" with MCUmgr SMP service",
			CONFIG_BT_DEVICE_NAME);
	}
}

static void adv_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	start_advertising();
}

static void on_connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		LOG_WRN("BLE connect failed (err 0x%02x)", err);
		k_work_schedule(&s_adv_work, K_MSEC(100));
		return;
	}

	LOG_INF("OTA client connected");
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);
	LOG_INF("OTA client disconnected (reason 0x%02x); resuming advertising", reason);
	k_work_schedule(&s_adv_work, K_MSEC(100));
}

BT_CONN_CB_DEFINE(s_conn_callbacks) = {
	.connected = on_connected,
	.disconnected = on_disconnected,
};

/**
 * Derive a deterministic static random BLE address for the slot1 OTA loader so
 * Windows/Android Centrals never reuse cached slot0 LTK bonds or NUS GATT DBs.
 */
static void configure_ota_static_addr(void)
{
	bt_addr_le_t addr;

	addr.type = BT_ADDR_LE_RANDOM;
	if (esp_read_mac(addr.a.val, ESP_MAC_BT) == ESP_OK) {
		addr.a.val[0] ^= 0x5A;
		/* Static random addresses require bits [47:46] = 11b (MSB val[5]). */
		addr.a.val[5] |= 0xC0;
	} else {
		static const uint8_t fallback[6] = { 0x11, 0x22, 0x33, 0x4F, 0x54, 0xC1 };

		memcpy(addr.a.val, fallback, sizeof(fallback));
	}

	int id = bt_id_create(&addr, NULL);

	if (id < 0) {
		LOG_WRN("bt_id_create failed (%d); using default HCI address", id);
	}
}

int ota_bt_start(void)
{
	int err;

	k_work_init_delayable(&s_adv_work, adv_work_handler);
	configure_ota_static_addr();

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth enable failed (err %d)", err);
		return err;
	}

	start_advertising();
	return 0;
}

