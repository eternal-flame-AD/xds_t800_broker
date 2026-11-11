#pragma once

#include "remote_buttons.h"
#include <ant_channel_config.h>
#include <ant_error.h>
#include <ant_init.h>
#include <ant_interface.h>
#include <ant_parameters.h>
#include <zephyr/kernel.h>

#include <stdatomic.h>

struct ant_control_s {
  struct k_work_delayable tx_work;
  _Atomic uint8_t pending_page_request;
  _Atomic uint32_t pending_command;
  uint8_t channel_number;
  uint8_t cmd_seq;
  uint16_t serial_number;
  uint32_t last_keep_alive;
};

void ant_control_init(struct ant_control_s *p_control, uint8_t channel_number);

void ant_control_evt_handler(ant_evt_t *p_ant_evt,
                             struct ant_control_s *p_control);

void ant_control_send_button(struct ant_control_s *p_control,
                             enum remote_buttons button);