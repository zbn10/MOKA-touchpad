#pragma once

#define VERSION_MAJOR 1
#define VERSION_MINOR 0
#define VERSION_PATCH 0

#include "i2c_control.h"

/*
     VCC 1   20 GND
  Y0 PA4 2   19 PA3
  Y1 PA5 3   18 PA2 (SCL)
  Y2 PA6 4   17 PA1 (SDA)
     PA7 5   16 PA0 (UPDI)
  X4 PB5 6   15 PC3 X2
  X3 PB4 7   14 PC2 X1
     PB3 8   13 PC1 X0
     PB2 9   12 PC0 Y3
     PB1 10  11 PB0 Y4
*/

#define PIN_X0 PIN_PC1
#define PIN_X1 PIN_PC2
#define PIN_X2 PIN_PC3
#define PIN_X3 PIN_PB4
#define PIN_X4 PIN_PB5
#define PIN_Y0 PIN_PA4
#define PIN_Y1 PIN_PA5
#define PIN_Y2 PIN_PA6
#define PIN_Y3 PIN_PC0
#define PIN_Y4 PIN_PB0

#define MAX_COLS 5
#define MAX_ROWS 5
#define TOUCH_SCALE 800 // mutual matrix 0.0-4.0 to logical position 0-3200

class MutualCapStateMachine {
public:
  MutualCapStateMachine(uint8_t c, uint8_t r) : cols(c), rows(r) {
    if(cols > MAX_COLS) cols = MAX_COLS;
    if(rows > MAX_ROWS) rows = MAX_ROWS;
    memset(&touch, 0, sizeof(touch));
    memset(&delta, 0, sizeof(delta));
    memset(&delta_prev, 0, sizeof(delta_prev));
    memset(&tpdata, 0, sizeof(tpdata));
  }

  I2CTPData& getTPData() {
    return(tpdata);
  }

  I2CTPRawData* getTPRawData() {
    tprawdata.x = cols;
    tprawdata.y = rows;
    for(uint8_t y = 0; y < rows; y++) {
      tprawdata.touch[y] = 0;
      for(uint8_t x = 0; x < cols; x++) {
        tprawdata.v[y][x] = delta[y][x] >> 1;
        if(touch[y][x]) {
          tprawdata.touch[y] |= (1 << x);
        }
      }
    }
    return(&tprawdata);
  }

  void setState(uint8_t x, uint8_t y, bool t, int16_t d) {
    if(x >= cols || y >= rows) return;
    touch[y][x] = t;
    delta_prev[y][x] = delta[y][x];
    delta[y][x] = d;
  }

  void process(unsigned long now);
  void calibrationEMA(unsigned long now);
  void finishCalibrationEMA();
  void setDeadzone(float x, float y) {
    deadzone_x = max(min(x, 100.0f), 0.5f * 3);
    deadzone_y = max(min(y, 100.0f), 0.5f * 3);
  }
  float getDeadzoneX() {
    return(deadzone_x);
  }
  float getDeadzoneY() {
    return(deadzone_y);
  }

private:
  uint8_t cols;
  uint8_t rows;
  bool touch[MAX_COLS][MAX_ROWS];
  int32_t delta[MAX_COLS][MAX_ROWS];
  int32_t delta_prev[MAX_COLS][MAX_ROWS];
  bool touching = false;
  int32_t pos_x = 0, pos_y = 0;
  int32_t pos_x_prev = 0, pos_y_prev = 0;
  unsigned long last_update = 0;
  I2CTPData tpdata;
  I2CTPRawData tprawdata;

  float deadzone_x = 0, deadzone_y = 0;
  float noise_x, noise_y;
  bool calibrating = false;
  uint16_t ema_count;
};


class CircularBuffer : public Stream {
  public:
    CircularBuffer() {}
    void setStream(Stream *s) {
      stream = s;
    }
    uint16_t copy(volatile uint8_t *dst, uint16_t dstlen) {
      uint16_t p_dst = 0;
      while(p_dst < dstlen && len) {
        dst[p_dst++] = buf[start++];
        if(start >= sizeof(buf)) start = 0;
        len--;
      }
      return(p_dst);
    }
    size_t write(uint8_t b) override {
      if(stream) {
        stream->write(b);
        return(1);
      }

      uint16_t pos = start + len;
      if(pos >= sizeof(buf)) pos -= sizeof(buf);
      buf[pos] = b;
      len++;
      if(len > sizeof(buf)) {
        start++;
        if(start >= sizeof(buf)) start = 0;
        len = sizeof(buf);
      }
      return(1);
    }
    int available() override { return(0); }
    int read() override { return(0); }
    int peek() override { return(0); }
    void flush() override {}
  private:
    Stream *stream = nullptr;
    volatile uint8_t buf[600];
    volatile uint16_t start = 0;
    volatile uint16_t len = 0;
};


void usersigDeadzoneUpdate(float x, float y);
void usersigDeadzoneRead(float &x, float &y);

