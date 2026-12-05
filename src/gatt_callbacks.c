#include "gatt_callbacks.h"
#include "zephyr/bluetooth/conn.h"
#include "zephyr/bluetooth/hci_types.h"
#include "zephyr/bluetooth/uuid.h"
#include "zephyr/sys/byteorder.h"
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(gatt_callbacks, CONFIG_BT_GATT_LOG_LEVEL);

static void
on_subscribed_report_success(struct bt_conn *conn, uint8_t status,
                             struct bt_gatt_subscribe_params *params) {
  if (status != 0) {
    LOG_ERR("Subscribed check failed (ignored): %d", status);
  } else {
    LOG_INF("Subscribed check success: %d", status);
  }
}

void on_subscribed_check_success(struct bt_conn *conn, uint8_t status,
                                 struct bt_gatt_subscribe_params *params) {
  if (status != 0) {
    LOG_ERR("Subscribed check failed: %d", status);
    bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
  } else {
    LOG_INF("Subscribed check success: %d", status);
  }
}

void gatt_subscriber_reset(struct gatt_subscriber *subscriber) {
  subscriber->status = GATT_SUBSCRIBE_UNINIT;
  memset(&subscriber->sub_params, 0, sizeof(subscriber->sub_params));
  subscriber->sub_params.ccc_handle = BT_GATT_AUTO_DISCOVER_CCC_HANDLE;
  subscriber->sub_params.disc_params = &subscriber->sub_disc_params;
  memset(&subscriber->sub_disc_params, 0, sizeof(subscriber->sub_disc_params));
  subscriber->status = GATT_SUBSCRIBE_INIT;
}

void gatt_subscriber_init(struct gatt_subscriber *subscriber,
                          uint16_t value_handle, uint16_t ccc_value,
                          bt_gatt_notify_func_t notify, bool required) {
  if (subscriber->status != GATT_SUBSCRIBE_INIT) {
    if (subscriber->status != GATT_SUBSCRIBE_UNINIT) {
      LOG_WRN("Subscriber not in INIT state");
    }
    gatt_subscriber_reset(subscriber);
  }
  subscriber->sub_params.subscribe =
      required ? on_subscribed_check_success : on_subscribed_report_success;
  subscriber->sub_params.value_handle = value_handle;
  subscriber->sub_params.value = ccc_value;
  subscriber->sub_params.notify = notify;
  subscriber->status = GATT_SUBSCRIBE_READY;
}

int gatt_subscriber_subscribe(struct bt_conn *conn,
                              struct gatt_subscriber *subscriber,
                              uint16_t end_handle) {
  if (subscriber->status != GATT_SUBSCRIBE_READY) {
    LOG_ERR("Subscriber not ready to subscribe");
    return -EINVAL;
  }
  subscriber->sub_params.end_handle = end_handle;
  subscriber->status = GATT_SUBSCRIBE_SUBMITTED;
  int err = bt_gatt_subscribe(conn, &subscriber->sub_params);
  if (err) {
    LOG_ERR("Failed to subscribe: %d", err);
    if (subscriber->sub_params.subscribe == on_subscribed_check_success) {
      bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    }
    subscriber->status = GATT_SUBSCRIBE_FAILED;
    return err;
  }
  return true;
}

void bt_ccc_write_cb(const struct bt_gatt_attr *attr, const uint16_t value) {
  char uuid_str[BT_UUID_STR_LEN];
  bt_uuid_to_str((attr - 1)->uuid, uuid_str, sizeof(uuid_str));
  LOG_INF("notify CCC write: %d %s", value, uuid_str);
}

ssize_t gatt_read_u8_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        void *buf, uint16_t len, uint16_t offset) {
  uint8_t val = *(uint8_t *)attr->user_data;
  return bt_gatt_attr_read(conn, attr, buf, len, offset, &val, sizeof(val));
}

ssize_t gatt_read_u32_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                         void *buf, uint16_t len, uint16_t offset) {
  uint32_t val = sys_cpu_to_le32(*(uint32_t *)attr->user_data);
  return bt_gatt_attr_read(conn, attr, buf, len, offset, &val, sizeof(val));
}

ssize_t gatt_read_cstr_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset) {
  const char *val = (const char *)attr->user_data;
  if (!val) {
    val = "";
  }
  return bt_gatt_attr_read(conn, attr, buf, len, offset, val, strlen(val));
}