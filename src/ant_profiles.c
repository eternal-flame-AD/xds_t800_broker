#include "ant_profiles.h"
#include "advertiser.h"
#include "ant_bike_power.h"
#include "ant_control.h"
#include "central_t800.h"
#include <ant_channel_config.h>
#include <stdlib.h>

#undef RESET_POR
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(ant_profiles, LOG_LEVEL_INF);

struct ant_bike_power_s ant_profile_bike_power;
struct ant_environ_s ant_profile_environ;
struct ant_control_s ant_profile_control;

ant_channel_config_t bpwr_channel_config = {
    .channel_number = 0,
    .channel_type = 0x10,
    .ext_assign = 0,
    .rf_freq = 57,
    .transmission_type = 5,
    .device_type = 11,
    .device_number =
        CONFIG_ANT_FALLBACK_DEVICE_NUMBER, // to be filled by hardware id
    .channel_period = 8182,
    .network_number = ANT_NETWORK_ANTPLUS,
};

ant_channel_config_t environ_channel_config = {
    .channel_number = 1,
    .channel_type = 0x10,
    .ext_assign = 0,
    .rf_freq = 57,
    .transmission_type = 5,
    .device_type = 25,
    .device_number =
        CONFIG_ANT_FALLBACK_DEVICE_NUMBER, // to be filled by hardware id
    .channel_period = 65535,
    .network_number = ANT_NETWORK_ANTPLUS,
};

ant_channel_config_t control_channel_config = {
    .channel_number = 2,
    .channel_type = 0,
    .ext_assign = 0,
    .rf_freq = 57,
    .transmission_type = 0,
    .device_type = 16,
    .device_number = 0,
    .channel_period = 8192,
};

ant_channel_config_t antplus_generic_slave0_config = {
    .channel_number = 3,
    .channel_type = 0,
    .ext_assign = 0,
    .rf_freq = 57,
    .transmission_type = 0,
    .device_type = 0, // to be filled
    .device_number = 0,
    .channel_period = 0, // to be filled
    .network_number = ANT_NETWORK_ANTPLUS,
};

ant_channel_config_t antplus_generic_slave1_config = {
    .channel_number = 4,
    .channel_type = 0,
    .ext_assign = 0,
    .rf_freq = 57,
    .transmission_type = 0,
    .device_type = 0, // to be filled
    .device_number = 0,
    .channel_period = 0, // to be filled
    .network_number = ANT_NETWORK_ANTPLUS,
};

int ant_profile_setup(void) {
  int err;

  ant_bike_power_init(&ant_profile_bike_power,
                      central_t800_offset_compensation_start_ant);

  ant_environ_init(&ant_profile_environ);

#if IS_ENABLED(CONFIG_ANT_CONTROL)
  ant_control_init(&ant_profile_control, control_channel_config.channel_number);
#endif // IS_ENABLED(CONFIG_ANT_CONTROL)

  err = ant_channel_init(&environ_channel_config);
  if (err) {
    LOG_ERR("ant_channel_init failed: %d", err);
    return err;
  }

  err = ant_channel_init(&bpwr_channel_config);
  if (err) {
    LOG_ERR("ant_channel_init failed: %d", err);
    return err;
  }

  err = ant_channel_init(&control_channel_config);
  if (err) {
    LOG_ERR("ant_channel_init failed: %d", err);
    return err;
  }

#if IS_ENABLED(CONFIG_ANT_CONTROL)
  err = ant_channel_open(control_channel_config.channel_number);
  if (err) {
    LOG_ERR("ant_channel_open failed: %d", err);
    return err;
  }
#endif // IS_ENABLED(CONFIG_ANT_CONTROL)

  return 0;
}

uint32_t ant_profiles_create_device_number(uint32_t seed) {
  uint32_t device_number = seed % 65535 + 1;
  seed /= 65535;
  device_number |= (seed & 0x0F) << 16;
  return device_number;
}

static int ant_profiles_init_device_number(void) {
  uint32_t hwid_int = 0;
  if (hwinfo_get_device_id((uint8_t *)(&hwid_int), sizeof(hwid_int)) >= 0) {
    hwid_int = sys_be32_to_cpu(hwid_int);
    uint32_t device_number = ant_profiles_create_device_number(hwid_int);
    ant_profiles_set_device_number(device_number, false);
  }
  return 0;
}

int ant_profiles_set_device_number(uint32_t device_number, bool persist) {
  int err;
  if (device_number == 0 && persist) {
    ant_profiles_init_device_number();
    err = settings_delete(SETTINGS_ANT_SUBTREE
                          "/" SETTINGS_ANT_DEVICE_NUMBER_SEGMENT);
    if (err != 0) {
      return err;
    }
    return 0;
  }

  uint16_t device_number_low = device_number;
  if (!device_number_low)
    return -EINVAL;
  uint16_t device_number_high = device_number >> 16;
  if (device_number_high & (~0x0f))
    return -EINVAL;

  if (persist) {
    uint32_t device_number_be = sys_cpu_to_be32(device_number);
    err = settings_save_one(SETTINGS_ANT_SUBTREE
                            "/" SETTINGS_ANT_DEVICE_NUMBER_SEGMENT,
                            &device_number_be, sizeof(device_number_be));
    if (err != 0) {
      return err;
    }
  }

  ant_channel_config_t *configs[] = {&bpwr_channel_config,
                                     &environ_channel_config};
  for (size_t i = 0; i < ARRAY_SIZE(configs); i++) {
    configs[i]->transmission_type &= 0x0F;
    configs[i]->transmission_type |= device_number_high << 4;
    configs[i]->device_number = device_number_low;
  }

  ant_profile_control.serial_number = device_number & 0xffff;

  err = bt_adv_set_device_number(device_number);
  if (err) {
    LOG_ERR("Failed to set device number (err %d), BLE name will not be "
            "updated until reboot",
            err);
    return err;
  }
  return 0;
}

int ant_profiles_set_remote_device_number(uint32_t remote_device_number,
                                          bool persist) {
  int err;

  uint8_t old_transmission_type = control_channel_config.transmission_type;
  uint16_t old_device_number = control_channel_config.device_number;

  if (remote_device_number != 0) {
    control_channel_config.transmission_type =
        0x05 | ((remote_device_number >> 16) << 4);
    control_channel_config.device_number = remote_device_number & 0xffff;
  } else {
    control_channel_config.transmission_type = 0;
    control_channel_config.device_number = 0;
  }

  if (persist &&
      (old_transmission_type != control_channel_config.transmission_type ||
       old_device_number != control_channel_config.device_number)) {

    LOG_INF("Remote device number set to %d", remote_device_number);

    if (remote_device_number == 0) {
      err = settings_delete(SETTINGS_ANT_SUBTREE
                            "/" SETTINGS_ANT_REMOTE_DEVICE_NUMBER_SEGMENT);
      if (err != 0) {
        return err;
      }
    } else {
      uint32_t remote_device_number_be = sys_cpu_to_be32(remote_device_number);
      err = settings_save_one(
          SETTINGS_ANT_SUBTREE "/" SETTINGS_ANT_REMOTE_DEVICE_NUMBER_SEGMENT,
          &remote_device_number_be, sizeof(remote_device_number_be));
      if (err != 0) {
        return err;
      }
    }
  }

  return 0;
}

static int ant_settings_set(const char *name, size_t len,
                            settings_read_cb read_cb, void *cb_arg) {
  const char *next;
  int rc;

  if (settings_name_steq(name, SETTINGS_ANT_DEVICE_NUMBER_SEGMENT, &next) &&
      !next) {
    uint32_t device_number;
    if (len != sizeof(device_number)) {
      return -EINVAL;
    }
    rc = read_cb(cb_arg, &device_number, sizeof(device_number));
    if (rc >= 0) {
      device_number = sys_be32_to_cpu(device_number);
      if (0 == ant_profiles_set_device_number(device_number, false)) {
        LOG_INF("Device number set to %d from settings", device_number);
      };
      return 0;
    }
    return rc;
  }

  if (settings_name_steq(name, SETTINGS_ANT_REMOTE_DEVICE_NUMBER_SEGMENT,
                         &next) &&
      !next) {
    uint32_t remote_device_number;
    if (len != sizeof(remote_device_number)) {
      return -EINVAL;
    }
    rc = read_cb(cb_arg, &remote_device_number, sizeof(remote_device_number));
    if (rc >= 0) {
      remote_device_number = sys_be32_to_cpu(remote_device_number);
      if (0 ==
          ant_profiles_set_remote_device_number(remote_device_number, false)) {
        LOG_INF("Remote device number set to %d from settings",
                remote_device_number);
      };
      return 0;
    }
    return rc;
  }

  return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(ant, SETTINGS_ANT_SUBTREE, NULL,
                               ant_settings_set, NULL, NULL);

uint32_t ant_profiles_get_device_number(void) {
  uint32_t device_number = bpwr_channel_config.device_number;
  device_number |= (bpwr_channel_config.transmission_type >> 4) << 16;
  return device_number;
}

SYS_INIT(ant_profiles_init_device_number, APPLICATION,
         CONFIG_APPLICATION_INIT_PRIORITY);