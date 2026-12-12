# Allreal Zephyr OTA Loader — Way B (`MCUBOOT_MODE_FIRMWARE_UPDATER`)

Standalone `slot1` (`0x1E0000`) Bluetooth Low Energy MCUmgr SMP firmware updater + Web Bluetooth UI for **ESP32-C3** Zephyr controllers:
- **CPR Manikin Controller** (`../CPR_BLE_Zephyr_Controller_No_LED-main`, advertises as `CPR_121`)
- **AED Controller** (`../CPR_Zephyr_AED_Controller-master`, advertises as `AED_002`)

---

## 1. Way B Architecture (`slot0` App + `slot1` OTA Loader)

| Offset | Size | Devicetree Partition | Contents |
| :--- | :--- | :--- | :--- |
| `0x000000` | `64 KB` | `boot_partition` | **MCUboot** (`BOOT_FIRMWARE_LOADER`, `BOOT_FIRMWARE_LOADER_BOOT_MODE`, `BOOT_VALIDATE_SLOT0`) |
| `0x020000` | `1792 KB` | `slot0_partition` (`image-0`) | Active firmware: **CPR Manikin** or **AED Controller** (`zephyr.signed.bin`) |
| `0x1E0000` | `1792 KB` | `slot1_partition` (`image-1`) | **`Zephyr_OTA_Loader`** (advertises as `Manikin_OTA`, MCUmgr SMP over BLE) |
| `0x3B0000` | `192 KB` | `storage_partition` | Zephyr NVS / Settings (`BT` pairing bonds persist across OTA updates) |

### How `O1` + Retention Handoff Works
1. During normal use, MCUboot validates `slot0_partition` (`0x20000`) and boots `CPR_121` or `AED_002`.
2. MCUboot, `slot0` apps, and `slot1` OTA Loader all reserve the exact same 64-byte slice at the **top of `RTC_FAST_RAM` (`0x50001FC0..0x50001FFF`)**, shrinking `&rtc_fast_ram` to `0x50000000..0x50001FBF` (`0x1fc0`) to stay clear of `CONFIG_RESERVE_RTC_MEM` (`24 B`) and `SRAM1` ROM scratch memory.
3. `boot_mode0` (`zephyr,retention`, `reg = <0x0 0x4>`) uses prefix `[4f 54]` + 1-byte checksum `<1>` so cold power-cycles default safely to `slot0`.
4. Sending ASCII **`O1`** on BLE NUS RX:
   - Stops active peripherals cleanly (haptic/AED/air on Manikin; LEDs/buttons on AED)
   - Sends a 15-byte `PTYPE_OTA` (`0x0B`, `value = 1`) ACK packet on NUS TX
   - Calls `bootmode_set(BOOT_MODE_TYPE_BOOTLOADER)` (`#ifdef CONFIG_RETENTION_BOOT_MODE`)
   - Waits `150 ms` for the BLE ACK packet, then calls `sys_reboot(SYS_REBOOT_COLD)`
5. MCUboot detects `BOOT_MODE_TYPE_BOOTLOADER`, calls `bootmode_clear()`, and boots **`slot1_partition`** (`Zephyr_OTA_Loader`, advertising as `Manikin_OTA`).
6. [`UI/Allreal_CPR_OTA_Updater.html`](UI/Allreal_CPR_OTA_Updater.html) connects to `Manikin_OTA`, uploads `zephyr.signed.bin` directly into `slot0` (`image: 0`) using `240 B (Optimal)` SMP chunks (`CONFIG_IMG_ERASE_PROGRESSIVELY=y`), and triggers MCUmgr OS Reset (`group 0, id 5`).
7. On reset (or any power cycle), MCUboot boots the updated `slot0` application (or falls back to `slot1` if `slot0` fails SHA-256 verification).

---

## 2. Why This Solves Every Previous OTA Issue

| Issue Observed Previously | Root Cause | Fix in Way B Architecture |
| :--- | :--- | :--- |
| Uploaded `zephyr_103.bin` failed to boot after swap | Zephyr Simple-Boot (`--ram-only-header`) hardcoded `PARTITION_OFFSET(boot_partition) = 0x0` in `loader.c`, so `ota_1` could not boot | Native **MCUboot** (`CONFIG_BOOTLOADER_MCUBOOT=y` + `ROM_START_OFFSET=0x20`) derives XIP flash offset from `DT_CHOSEN(zephyr_code_partition)` (`0x20000` or `0x1E0000`) |
| Chrome Windows stuck switching between Connecting / Service Discovery | Sharing one BLE BD_ADDR between a bonded NUS/BAS app and an unbonded/SMP OTA server caused Windows GATT/LTK cache collisions | `Zephyr_OTA_Loader` derives an isolated static random MAC from `esp_read_mac(..., ESP_MAC_BT)`, enables `CONFIG_BT_GATT_SERVICE_CHANGED=y`, and uses open RW SMP characteristics (`CONFIG_MCUMGR_TRANSPORT_BT_PERM_RW=y`) |
| `Timeout waiting for device status notification` at 0% on `480 B` chunks | Oversized writes saturated BLE buffers; full-slot erase stalled chunk 0 | Web UI uses `240 B (Optimal)` chunks (`15 s` chunk-0 timeout); `Zephyr_OTA_Loader` enables `BT_L2CAP_TX_MTU=498`, `BT_BUF_ACL_RX_SIZE=502`, `MCUMGR_TRANSPORT_BT_REASSEMBLY=y`, `MCUMGR_TRANSPORT_BT_CONN_PARAM_CONTROL=y`, and `CONFIG_IMG_ERASE_PROGRESSIVELY=y` |
| Web Bluetooth blocked on `file://` | Chrome Web Bluetooth requires a secure context | Serve `UI/` via `http://localhost:8000` (`python -m http.server 8000`) |

---

## 3. Contents of `Zephyr_OTA_Loader/`
- `CMakeLists.txt`, `prj.conf`, `app.overlay`, `src/main.c`, `src/bluetooth.h`, `src/bluetooth.c` — `slot1` SMP OTA firmware
- `UI/Allreal_CPR_OTA_Updater.html` — Web Bluetooth updater (`CPR_`, `AED_`, `Manikin_` filters, `O1` switch, `240 B` SMP uploader)
- `README.md`, `.gitignore`, `.vscode/settings.json`

---

## 4. Build & One-Time USB Flash Setup (Zephyr Environment)

> **Prerequisites:** Activate your Zephyr workspace (`c:\zephyrproject\.venv\Scripts\Activate.ps1` and `west` environment). Always flash `zephyr.signed.bin` (never unsigned `zephyr.bin`) into `slot0` and `slot1`.

### A. Build `slot1` (`Zephyr_OTA_Loader`)
```powershell
cd c:\Users\sedhu\OneDrive\Desktop\IoT\Zephyr_OTA_Loader
west build -b esp32c3_devkitm --pristine
```
Output for `slot1` (`0x1E0000`): `build\zephyr\zephyr.signed.bin`

### B. Build **MCUboot (`0x0`) + `slot0` Application (`0x20000`)**

For **CPR Manikin (`CPR_121`)**:
```powershell
cd c:\Users\sedhu\OneDrive\Desktop\IoT\CPR_BLE_Zephyr_Controller_No_LED-main
west build -b esp32c3_devkitm --sysbuild --pristine -- -DEXTRA_CONF_FILE=ota.conf -DEXTRA_DTC_OVERLAY_FILE=ota.overlay
```
Outputs:
- MCUboot (`0x0`): `build\mcuboot\zephyr\zephyr.bin`
- Signed App (`0x20000`): `build\CPR_BLE_Zephyr_Controller_No_LED-main\zephyr\zephyr.signed.bin`

For **AED Controller (`AED_002`)**:
```powershell
cd c:\Users\sedhu\OneDrive\Desktop\IoT\CPR_Zephyr_AED_Controller-master
west build -b esp32c3_devkitm --sysbuild --pristine -- -DEXTRA_CONF_FILE=ota.conf -DEXTRA_DTC_OVERLAY_FILE=ota.overlay
```
Outputs:
- MCUboot (`0x0`): `build\mcuboot\zephyr\zephyr.bin`
- Signed App (`0x20000`): `build\CPR_Zephyr_AED_Controller-master\zephyr\zephyr.signed.bin`

### C. One-Time USB Provisioning (`esptool`)
Replace `COMx` with your board's serial port:

```powershell
# Example for CPR Manikin (replace path for AED Controller):
python -m esptool --chip esp32c3 --port COMx --baud 921600 write_flash -z `
  0x0      c:\Users\sedhu\OneDrive\Desktop\IoT\CPR_BLE_Zephyr_Controller_No_LED-main\build\mcuboot\zephyr\zephyr.bin `
  0x20000  c:\Users\sedhu\OneDrive\Desktop\IoT\CPR_BLE_Zephyr_Controller_No_LED-main\build\CPR_BLE_Zephyr_Controller_No_LED-main\zephyr\zephyr.signed.bin `
  0x1E0000 c:\Users\sedhu\OneDrive\Desktop\IoT\Zephyr_OTA_Loader\build\zephyr\zephyr.signed.bin
```

---

## 5. Wireless BLE OTA Updates (`Allreal_CPR_OTA_Updater.html`)

1. Serve `UI/`:
   ```powershell
   cd c:\Users\sedhu\OneDrive\Desktop\IoT\Zephyr_OTA_Loader\UI
   python -m http.server 8000
   ```
2. Open `http://localhost:8000/Allreal_CPR_OTA_Updater.html` in Google Chrome / Edge.
3. Click **Connect to Device**, select `CPR_121` or `AED_002`, and click **Switch to OTA Mode (`O1`)**.
4. Click **Connect to Device** again and select **`Manikin_OTA`**.
5. Choose the newly built `zephyr.signed.bin` (`240 B (Optimal)` chunk size) and click **Upload & Update Firmware**.
6. Wait for 100% completion and OS Reset—the board boots directly into the updated `slot0` application.

