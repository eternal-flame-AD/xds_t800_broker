#pragma once

#include "leds.h"
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/sys/iterable_sections.h>

struct central_profile {
  const char *name;
  const char *device_name_prefix;

  /* Called when a characteristic is found during discovery. */
  int (*on_discover_chrc)(struct bt_conn *conn,
                          const struct bt_gatt_service_val *svc,
                          const struct bt_gatt_chrc *chrc);

  /* Called after the whole connection is up. */
  void (*on_connected)(struct bt_conn *conn);

  /* Called when the central disconnects. */
  void (*on_disconnected)(struct bt_conn *conn, uint8_t reason);

  const struct bt_uuid *service_uuids[];
};

struct central_profile_instance {
  const struct central_profile *profile;
  bt_addr_le_t known_peer;
  uint8_t led_idx;
  struct bt_conn *conn;
  struct bt_gatt_discover_params discover_params;
  struct bt_gatt_discover_params discover_params_chrc;
  const struct bt_uuid *const *next_service_uuid;
  bool is_registered;
};

/*
 * Reset pairing for a specific profile or address.
 * If key is NULL, all profiles will be reset.
 * If key is a profile name, the corresponding profile will be reset.
 * If key is a address, the corresponding profile will be reset.
 *
 * @param key The key to reset pairing.
 * @return The number of profiles reset.
 */
uint8_t central_profile_reset_pairing(const char *key);

// LED will be assigned in central_profile_init
#define REGISTER_CENTRAL_PROFILE(name, val)                                    \
  STRUCT_SECTION_ITERABLE(central_profile_instance, name) = {                  \
      .profile = val,                                                          \
      .known_peer = {0},                                                       \
      .led_idx = NULL_LED_BIT,                                                 \
      .conn = NULL,                                                            \
      .next_service_uuid = NULL,                                               \
      .is_registered = false,                                                  \
  };
