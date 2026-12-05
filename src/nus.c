#include "nus.h"
#include "zephyr/logging/log_core.h"
#include <ctype.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/ring_buffer.h>

#include "gatt_callbacks.h"

static struct shell_transport_nus_ctx {
  shell_transport_handler_t evt_handler;
  void *evt_handler_context;
  struct ring_buf rb;
  uint8_t rb_buf[1024];
} ctx = {0};

/** @brief UUIDs of Nordic UART GATT Service.
 * Service: 6e400001-b5a3-f393-e0a9-e50e24dcca9e
 * RX Char: 6e400002-b5a3-f393-e0a9-e50e24dcca9e
 * TX Char: 6e400003-b5a3-f393-e0a9-e50e24dcca9e
 */
#define BT_UUID_NUS_SRV_VAL                                                    \
  BT_UUID_128_ENCODE(0x6e400001, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)
#define BT_UUID_NUS_RX_CHAR_VAL                                                \
  BT_UUID_128_ENCODE(0x6e400002, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)
#define BT_UUID_NUS_TX_CHAR_VAL                                                \
  BT_UUID_128_ENCODE(0x6e400003, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)

#define BT_UUID_NUS_SERVICE BT_UUID_DECLARE_128(BT_UUID_NUS_SRV_VAL)
#define BT_UUID_NUS_TX_CHAR BT_UUID_DECLARE_128(BT_UUID_NUS_TX_CHAR_VAL)
#define BT_UUID_NUS_RX_CHAR BT_UUID_DECLARE_128(BT_UUID_NUS_RX_CHAR_VAL)

static const char msg_buffer_full[] = "Buffer full\r\n";

static ssize_t received(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        const void *buf, uint16_t len, uint16_t offset,
                        uint8_t flags);

BT_GATT_SERVICE_DEFINE(
    nus_svc, BT_GATT_PRIMARY_SERVICE(BT_UUID_NUS_SERVICE),
    BT_GATT_CHARACTERISTIC(BT_UUID_NUS_TX_CHAR, BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_NONE, NULL, NULL, NULL),
    BT_GATT_CCC(bt_ccc_write_cb, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_AUTHEN),
    BT_GATT_CHARACTERISTIC(BT_UUID_NUS_RX_CHAR,
                           BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE_AUTHEN, NULL, received, &ctx));

static int init(const struct shell_transport *transport, const void *config,
                shell_transport_handler_t evt_handler, void *context) {
  ctx.evt_handler = evt_handler;
  ctx.evt_handler_context = context;
  return 0;
}

static int uninit(const struct shell_transport *transport) { return 0; }

static int enable(const struct shell_transport *transport, bool blocking_tx) {
  if (blocking_tx)
    return -ENOTSUP;

  return 0;
}

static int read(const struct shell_transport *transport, void *data,
                size_t length, size_t *cnt) {
  *cnt = ring_buf_get(&ctx.rb, data, length);
  return 0;
}

static void write_done(struct bt_conn *conn, void *user_data) {
  if (ctx.evt_handler)
    ctx.evt_handler(SHELL_TRANSPORT_EVT_TX_RDY, ctx.evt_handler_context);
}

static int write(const struct shell_transport *transport, const void *data,
                 size_t length, size_t *cnt) {
  *cnt = length;

  struct bt_gatt_notify_params tx_params = {
      .attr = nus_svc.attrs,
      .uuid = BT_UUID_NUS_TX_CHAR,
      .data = data,
      .len = length,
      .func = write_done,
  };

  bt_gatt_notify_cb(NULL, &tx_params);

  return 0;
}

static const struct shell_transport_api shell_transport_nus_api = {
    .init = init,
    .uninit = uninit,
    .enable = enable,
    .write = write,
    .read = read,
};

static const struct shell_transport shell_transport_nus = {
    .api = &shell_transport_nus_api, .ctx = &ctx};

SHELL_DEFINE(shell_nus, ">", &shell_transport_nus, 512, 100,
             SHELL_FLAG_OLF_CRLF);

static ssize_t received(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                        const void *buf, uint16_t len, uint16_t offset,
                        uint8_t flags) {
  struct shell_transport_nus_ctx *nus_ctx = attr->user_data;
  uint32_t capacity = ring_buf_space_get(&nus_ctx->rb);
  if (ctx.evt_handler && capacity >= len + 1) {
    uint32_t written = ring_buf_put(&nus_ctx->rb, buf, len);
    if (written) {
      ctx.evt_handler(SHELL_TRANSPORT_EVT_RX_RDY, ctx.evt_handler_context);
    }
    return written;
  }
  bt_gatt_notify_uuid(conn, BT_UUID_NUS_TX_CHAR, nus_svc.attrs, msg_buffer_full,
                      sizeof(msg_buffer_full) - 1);
  return 0;
}

int nus_init() {
  ring_buf_init(&ctx.rb, sizeof(ctx.rb_buf), ctx.rb_buf);
  struct shell_backend_config_flags cfg = SHELL_DEFAULT_BACKEND_CONFIG_FLAGS;
  cfg.echo = 0;
  cfg.use_colors = 0;
  cfg.use_vt100 = 0;

  return shell_init(&shell_nus, NULL, cfg, true, LOG_LEVEL_INF);
}
