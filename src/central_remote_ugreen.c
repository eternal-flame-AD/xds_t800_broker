#include "central_profile.h"
#include "gatt_callbacks.h"
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#if IS_ENABLED(ANT_CONTROL)
#include "ant_profiles.h"
#endif

#include "leds.h"
#include "remote_buttons.h"

struct button_map_entry_s {
  enum remote_buttons button;
  uint8_t report_len;
  uint8_t report_data[];
};

static const struct button_map_entry_s button_map_entry_ok = {
    .button = REMOTE_BUTTON_OK,
    .report_len = 4,
    .report_data = {0x03, 0xf4, 0x01, 0x19}};

static const struct button_map_entry_s button_map_entry_prev = {
    .button = REMOTE_BUTTON_PREV,
    .report_len = 4,
    .report_data = {0x03, 0x00, 0x12, 0x34}};

static const struct button_map_entry_s button_map_entry_next1 = {
    .button = REMOTE_BUTTON_NEXT, .report_len = 2, .report_data = {0xea, 0x00}};

static const struct button_map_entry_s button_map_entry_next2 = {
    .button = REMOTE_BUTTON_NEXT, .report_len = 2, .report_data = {0xe9, 0x00}};

static const struct button_map_entry_s button_map_entry_left = {
    .button = REMOTE_BUTTON_LEFT,
    .report_len = 4,
    .report_data = {0x02, 0x2c, 0x41, 0x12}};

static const struct button_map_entry_s button_map_entry_right = {
    .button = REMOTE_BUTTON_RIGHT,
    .report_len = 4,
    .report_data = {0x02, 0xbc, 0x42, 0x12}};

static const struct button_map_entry_s button_map_entry_up = {
    .button = REMOTE_BUTTON_UP,
    .report_len = 4,
    .report_data = {0x02, 0xf4, 0xe1, 0x15}};

static const struct button_map_entry_s button_map_entry_down = {
    .button = REMOTE_BUTTON_DOWN,
    .report_len = 4,
    .report_data = {0x02, 0xf4, 0xc1, 0x26}};

static const struct button_map_entry_s *const button_map_entry_list[] = {
    &button_map_entry_ok,    &button_map_entry_prev, &button_map_entry_next1,
    &button_map_entry_next2, &button_map_entry_left, &button_map_entry_right,
    &button_map_entry_up,    &button_map_entry_down,
};

LOG_MODULE_REGISTER(central_ugreen, LOG_LEVEL_INF);

#define MAX_HID_REPORTS 10

static uint8_t report_count = 0;

static struct gatt_subscriber hid_report_subscribers[MAX_HID_REPORTS] = {0};

static uint8_t on_hid_report_notify_cb(struct bt_conn *conn,
                                       struct bt_gatt_subscribe_params *params,
                                       const void *data, uint16_t length) {
  if (length > 20) {
    LOG_ERR("HID report length is too long: %d", length);
    return BT_GATT_ITER_CONTINUE;
  }
  const uint8_t *incoming = data;
  char hex_str[20 * 2 + 1] = {0};
  for (int i = 0; i < length; i++) {
    sprintf(hex_str + i * 2, "%02X", incoming[i]);
  }
  LOG_INF("HID report: %s", hex_str);
  for (int i = 0; i < ARRAY_SIZE(button_map_entry_list); i++) {
    if (button_map_entry_list[i]->report_len == length) {
      if (memcmp(button_map_entry_list[i]->report_data, incoming, length) ==
          0) {
        LOG_INF("Button: %d", button_map_entry_list[i]->button);
        led_data_activity();
#if IS_ENABLED(ANT_CONTROL)
        ant_control_send_button(&ant_profile_control,
                                button_map_entry_list[i]->button);
#endif
      }
    }
  }
  return BT_GATT_ITER_CONTINUE;
}

static int on_discover_chrc(struct bt_conn *conn,
                            const struct bt_gatt_service_val *svc,
                            const struct bt_gatt_chrc *chrc) {
  const uint16_t end_handle = chrc ? chrc->value_handle : svc->end_handle;

  for (size_t i = 0; i < MIN(report_count, ARRAY_SIZE(hid_report_subscribers));
       i++) {
    if (hid_report_subscribers[i].status == GATT_SUBSCRIBE_READY) {
      gatt_subscriber_subscribe(conn, &hid_report_subscribers[i], end_handle);
    }
  }
  if (!chrc) {
    return 0;
  }
  if (0 == bt_uuid_cmp(svc->uuid, BT_UUID_HIDS)) {
    if (0 == bt_uuid_cmp(chrc->uuid, BT_UUID_HIDS_REPORT)) {
      gatt_subscriber_reset(&hid_report_subscribers[report_count]);
      gatt_subscriber_init(&hid_report_subscribers[report_count],
                           chrc->value_handle, BT_GATT_CCC_NOTIFY,
                           on_hid_report_notify_cb, true);
      report_count++;

      if (report_count >= MAX_HID_REPORTS) {
        LOG_ERR("Too many HID report endpoints found");
        return -ENOMEM;
      }
    }
  }

  return 0;
}

static void on_connected(struct bt_conn *conn) {
  if (!report_count) {
    LOG_WRN("No HID reports subscribed");
    bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
  }
  LOG_INF("on_connected with %d report(s)", report_count);
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason) {
  report_count = 0;
  LOG_INF("on_disconnected, reason: %d", reason);
}

const static struct central_profile central_ugreen_profile = {
    .name = "ugreen_remote",
    .device_name_prefix = "UGREEN-",

    .on_discover_chrc = on_discover_chrc,
    .on_connected = on_connected,
    .on_disconnected = on_disconnected,

    .service_uuids = {BT_UUID_HIDS, NULL},
};

REGISTER_CENTRAL_PROFILE(ugreen, &central_ugreen_profile);