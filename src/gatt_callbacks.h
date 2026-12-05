#pragma once

#include <sys/types.h>
#include <zephyr/bluetooth/gatt.h>

enum gatt_subscribe_status {
  GATT_SUBSCRIBE_UNINIT, // initial state
  GATT_SUBSCRIBE_INIT,
  GATT_SUBSCRIBE_READY,     // characteristic found, to be called by the next
                            // discovery function call to fill in the end handle
  GATT_SUBSCRIBE_SUBMITTED, // subscription is in progress
  GATT_SUBSCRIBE_FAILED,    // subscription failed
};

struct gatt_subscriber {
  enum gatt_subscribe_status status;
  struct bt_gatt_subscribe_params sub_params;
  // no need to fill in, will be filled by stack
  struct bt_gatt_discover_params sub_disc_params;
};

void gatt_subscriber_reset(struct gatt_subscriber *subscriber);
void gatt_subscriber_init(struct gatt_subscriber *subscriber,
                          uint16_t value_handle, uint16_t ccc_value,
                          bt_gatt_notify_func_t notify, bool required);
int gatt_subscriber_subscribe(struct bt_conn *conn,
                              struct gatt_subscriber *subscriber,
                              uint16_t end_handle);

void on_subscribed_check_success(struct bt_conn *conn, uint8_t status,
                                 struct bt_gatt_subscribe_params *params);

void bt_ccc_write_cb(const struct bt_gatt_attr *attr, const uint16_t value);

ssize_t gatt_read_u8_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        void *buf, uint16_t len, uint16_t offset);
ssize_t gatt_read_u32_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                         void *buf, uint16_t len, uint16_t offset);
ssize_t gatt_read_cstr_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset);