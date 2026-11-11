#include "ant_control.h"
#include "ant_error.h"
#include "ant_interface.h"
#include "ant_parameters.h"
#include "ant_profiles.h"
#include "remote_buttons.h"
#include "zephyr/kernel.h"

#include <stdlib.h>
#include <zephyr/logging/log.h>

#include <ant_profiles/common/pages/ant_common_page_80.h>
#include <ant_profiles/common/pages/ant_common_page_81.h>

LOG_MODULE_REGISTER(ant_control, LOG_LEVEL_INF);

static void ant_control_send_command(struct ant_control_s *p_control,
                                     uint16_t command, bool retry) {
  uint8_t cmd_seq = p_control->cmd_seq++;
  uint8_t page[8] = {
      73,
      p_control->serial_number & 0xff,
      p_control->serial_number >> 8,
      1,
      0,
      cmd_seq,
      command & 0xff,
      command >> 8,
  };
  p_control->last_keep_alive = k_uptime_get_32();
  ant_err_t err =
      ant_acknowledge_message_tx(p_control->channel_number, sizeof(page), page);
  if (retry && err != NRF_ANT_SUCCESS &&
      err != NRF_ANT_ERROR_CHANNEL_IN_WRONG_STATE &&
      err != NRF_ANT_ERROR_CHANNEL_NOT_OPENED) {
    LOG_ERR("Failed to send command: %d, scheduling for later", err);
    atomic_store(&p_control->pending_command, (uint32_t)command | 0x10000);
    uint8_t random_value = rand();
    k_work_schedule(&p_control->tx_work, K_MSEC(5 + (random_value & 15)));
  }
}

static void ant_control_tx_work_handler(struct k_work *work) {
  struct k_work_delayable *dwork =
      CONTAINER_OF(work, struct k_work_delayable, work);
  struct ant_control_s *p_control =
      CONTAINER_OF(dwork, struct ant_control_s, tx_work);
  uint8_t page_request = atomic_fetch_and(&p_control->pending_page_request, 0);
  ant_common_page80_data_t page_80;
  ant_common_page81_data_t page_81;
  uint8_t page_data[8] = {page_request};
  ant_err_t err = NRF_ANT_SUCCESS;
  if (page_request != 0) {
    switch (page_request) {
    case 80:
      page_80 = ANT_COMMON_page80(CONFIG_ANT_HW_VERSION, CONFIG_ANT_MFG_ID,
                                  CONFIG_ANT_MODEL_NUM);
      ant_common_page_80_encode(page_data + 1, &page_80);
      err = ant_acknowledge_message_tx(p_control->channel_number,
                                       sizeof(page_data), page_data);
      break;
    case 81:
      page_81 =
          ANT_COMMON_page81(APP_VERSION_INT, 0xff, p_control->serial_number);
      ant_common_page_81_encode(page_data + 1, &page_81);
      err = ant_acknowledge_message_tx(p_control->channel_number,
                                       sizeof(page_data), page_data);
      break;
    default:
      LOG_WRN("Unhandled page request: %d", page_request);
      break;
    }
    if (err != NRF_ANT_SUCCESS) {
      LOG_ERR("Failed to send page request response: %d", err);
    }
  } else {
    uint32_t uptime = k_uptime_get_32();

    uint32_t command = atomic_fetch_and(&p_control->pending_command, 0);
    if (command != 0) {
      LOG_INF("Command received: %d", command);
      p_control->last_keep_alive = uptime;
      ant_control_send_command(p_control, command & 0xffff, false);
    }
  }
}

void ant_control_init(struct ant_control_s *p_control, uint8_t channel_number) {
  p_control->channel_number = channel_number;
  p_control->cmd_seq = 0;
  p_control->last_keep_alive = k_uptime_get_32() - 5000;
  p_control->pending_command = 0;
  p_control->pending_page_request = 0;
  k_work_init_delayable(&p_control->tx_work, ant_control_tx_work_handler);
}

void ant_control_evt_handler(ant_evt_t *p_ant_evt,
                             struct ant_control_s *p_control) {

  switch (p_ant_evt->event) {
  case EVENT_RX: {
    uint16_t device_number;
    uint8_t device_type;
    uint8_t transmit_type;
    ant_channel_id_get(p_control->channel_number, &device_number, &device_type,
                       &transmit_type);
    if (device_number != 0 && (transmit_type & 0x0f) == 0x05) {
      uint32_t remote_device_number = device_number;
      remote_device_number |= (transmit_type >> 4) << 16;
      ant_profiles_set_remote_device_number(remote_device_number, true);
    }
    if (p_ant_evt->message.ANT_MESSAGE_ucMesgID == MESG_BROADCAST_DATA_ID) {
      uint8_t page_no = p_ant_evt->message.ANT_MESSAGE_aucPayload[0];

      if (page_no == 2) {
        uint8_t capabilities = p_ant_evt->message.ANT_MESSAGE_aucPayload[7];
        if (0 == (capabilities & BIT(4))) {
          LOG_WRN("Remote device is not capable of receiving generic commands");
        }
      } else if (page_no == 70) {
        uint8_t request_type = p_ant_evt->message.ANT_MESSAGE_aucPayload[7];
        if (request_type == 0x03) {
          // master requested a page from us
          uint16_t serial_number =
              p_ant_evt->message.ANT_MESSAGE_aucPayload[1] |
              (p_ant_evt->message.ANT_MESSAGE_aucPayload[2] << 8);
          if (serial_number == p_control->serial_number) {
            // respond with the requested page
            uint8_t requested_page =
                p_ant_evt->message.ANT_MESSAGE_aucPayload[6];
            atomic_store(&p_control->pending_page_request, requested_page);
          }
        }
      }
      uint8_t random_value = rand();
      k_work_schedule(&p_control->tx_work, K_MSEC(5 + (random_value & 15)));
    }
  } break;

  case EVENT_RX_FAIL:
    LOG_WRN("Missed RX frame");
    break;
  case EVENT_RX_SEARCH_TIMEOUT:
    LOG_WRN("RX search timeout");
    if (ant_channel_open(p_ant_evt->channel) != 0) {
      LOG_ERR("Failed to open channel");
    }
    break;
  case EVENT_RX_FAIL_GO_TO_SEARCH:
    LOG_WRN("RX failed and going to search");
    break;
  default:
    break;
  }
}

void ant_control_send_button(struct ant_control_s *p_control,
                             enum remote_buttons button) {
  uint16_t command = 32768; // default: press "Edge" key
  switch (button) {
  case REMOTE_BUTTON_LEFT:
    command = CONFIG_ANT_CONTROL_CMD_LEFT;
    break;
  case REMOTE_BUTTON_UP:
    command = CONFIG_ANT_CONTROL_CMD_UP;
    break;
  case REMOTE_BUTTON_RIGHT:
    command = CONFIG_ANT_CONTROL_CMD_RIGHT;
    break;
  case REMOTE_BUTTON_DOWN:
    command = CONFIG_ANT_CONTROL_CMD_DOWN;
    break;
  case REMOTE_BUTTON_OK:
    command = 32768;
    break;
  case REMOTE_BUTTON_NEXT:
    command = 36;
    break;
  case REMOTE_BUTTON_PREV:
    command = 32769;
    break;
  default:
    break;
  }
  ant_control_send_command(p_control, command, true);
}
