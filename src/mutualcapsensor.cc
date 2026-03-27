#include <Arduino.h>
#include "touchpad.h"

#if defined(DEBUG)
extern CircularBuffer dmsg;
extern bool isDebugMode;
#endif

void MutualCapStateMachine::process(unsigned long now) {
  // simple touch detection
  bool touch_exists = false;
  for(uint8_t y = 0; y < rows; y++) {
    for(uint8_t x = 0; x < cols; x++) {
      touch_exists |= touch[y][x];
    }
  }

  // calculate the vertice
  int32_t sum_delta = 0;
  int32_t weighted_x = 0;
  int32_t weighted_y = 0;
  int32_t delta_max = 0;
  for(uint8_t y = 0; y < rows; y++) {
    for(uint8_t x = 0; x < cols; x++) {
      int32_t d = ((touch[y][x] && delta[y][x] >= 0) ? delta[y][x] : 0);
      if(d > delta_max) delta_max = d;
      sum_delta += d;
      weighted_x += d * x;
      weighted_y += d * y;
    }
  }

  if(!touch_exists || sum_delta < 10) {
    tpdata.x = 0;
    tpdata.y = 0;
    tpdata.touch = 0;
    touching = false;
    return;
  }

  tpdata.touch = I2CTPData_TOUCH | I2CTPData_SET_DELTAMAX(delta_max);
  // filtering will be done on the main MCU.

  if(!touching) {
    touching = true;
    last_update = now;
    pos_x = (weighted_x * TOUCH_SCALE) / sum_delta;
    pos_y = (weighted_y * TOUCH_SCALE) / sum_delta;
    pos_x_prev = pos_x;
    pos_y_prev = pos_y;
  }
  
  else {
    unsigned long update_delay = now - last_update;
    if(update_delay > 50) {
      pos_x = (weighted_x * TOUCH_SCALE) / sum_delta;
      pos_y = (weighted_y * TOUCH_SCALE) / sum_delta;
      pos_x = (pos_x < 0 ? 0 : (pos_x > cols * TOUCH_SCALE ? cols * TOUCH_SCALE : pos_x));
      pos_y = (pos_y < 0 ? 0 : (pos_y > rows * TOUCH_SCALE ? rows * TOUCH_SCALE : pos_y));
  
      // apply deadzone filtering
      uint32_t dx = abs(pos_x - pos_x_prev);
      if(dx < deadzone_x) pos_x = pos_x_prev;
      uint32_t dy = abs(pos_y - pos_y_prev);
      if(dy < deadzone_y) pos_y = pos_y_prev;

      pos_x_prev = pos_x;
      pos_y_prev = pos_y;
    }
  }
  
  tpdata.x = (uint16_t)pos_x;
  tpdata.y = (uint16_t)pos_y;
}

void MutualCapStateMachine::calibrationEMA(unsigned long now) {
  if(!calibrating) {
    calibrating = true;
    last_update = now;
  }

  // simple touch detection
  bool touch_exists = false;
  for(uint8_t y = 0; y < rows; y++) {
    for(uint8_t x = 0; x < cols; x++) {
      touch_exists |= touch[y][x];
    }
  }

  // calculate the vertice
  int32_t sum_delta = 0;
  int32_t weighted_x = 0;
  int32_t weighted_y = 0;
  int32_t delta_max = 0;
  for(uint8_t y = 0; y < rows; y++) {
    for(uint8_t x = 0; x < cols; x++) {
      int32_t d = ((touch[y][x] && delta[y][x] >= 0) ? delta[y][x] : 0);
      if(d > delta_max) delta_max = d;
      sum_delta += d;
      weighted_x += d * x;
      weighted_y += d * y;
    }
  }

  if(!touch_exists || sum_delta < 10) {
    touch_exists = false;
    ema_count = 0;
    last_update = now;
  } else {
    pos_x = (weighted_x * TOUCH_SCALE) / sum_delta;
    pos_y = (weighted_y * TOUCH_SCALE) / sum_delta;
    ema_count++;
  }

#define movement_threshold 50
  unsigned long update_delay = now - last_update;
  if(update_delay > 50) {
    uint16_t dx = (int16_t)abs(pos_x - pos_x_prev);
    uint16_t dy = (int16_t)abs(pos_y - pos_y_prev);
    if (dx * dx + dy * dy < movement_threshold * movement_threshold) {
      // set a minimum noise level to prevent deadzone from becoming too small
      noise_x = max(noise_x * 0.99f + dx * 0.01f, 0.5f);
      noise_y = max(noise_y * 0.99f + dy * 0.01f, 0.5f);
    }
    if(update_delay % 100 == 0) {
      dmsg.print("[D] cal dx=");
      dmsg.print(dx);
      dmsg.print(", dy=");
      dmsg.print(dy);
      dmsg.print(", ema_count=");
      dmsg.print(ema_count);
      dmsg.print(", noise_x=");
      dmsg.print(noise_x);
      dmsg.print(", noise_y=");
      dmsg.print(noise_y);
      dmsg.print('\n');
    }
    deadzone_x = noise_x * 3;
    deadzone_y = noise_y * 3;

    pos_x_prev = pos_x;
    pos_y_prev = pos_y;
  }
}

void MutualCapStateMachine::finishCalibrationEMA() {
  calibrating = false;
  usersigDeadzoneUpdate(deadzone_x, deadzone_y);
}
