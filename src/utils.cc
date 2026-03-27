#include <Arduino.h>
#include <USERSIG.h>
#include "touchpad.h"

typedef union {
  uint8_t buf[sizeof(float)*2];
  struct {
    float x;
    float y;
  } deadzone;
} usersig_data_t;

void usersigDeadzoneUpdate(float x, float y) {
  /*
    address: data
    0-3: deadzone_x
    4-7: deadzone_y
  */
  usersig_data_t data = {
    .deadzone = {x, y}
  };

  for(unsigned int i = 0; i < sizeof(data); i++) {
    USERSIG.update(i, data.buf[i]);
  }
}

void usersigDeadzoneRead(float &x, float &y) {
  usersig_data_t data;
  for(unsigned int i = 0; i < sizeof(data); i++) {
    data.buf[i] = USERSIG.read(i);
  }

  x = data.deadzone.x;
  y = data.deadzone.y;
}

void usersigReset() {
  usersig_data_t data;
  for(unsigned int i = 0; i < sizeof(data); i++) {
    USERSIG.update(i, 0xff);
  }
}

