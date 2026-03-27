#include <Wire.h>
#include <megaTinyCore.h>
#include <ptc.h>
#include "src/i2c_control.h"
#include "src/touchpad.h"


#if !defined(COLS) || COLS > MAX_COLS
#error "Define COLS to a value between 1 and 5"
#endif
#if !defined(ROWS) || ROWS > MAX_ROWS
#error "Define ROWS to a value between 1 and 5"
#endif

#ifndef TPNUM
#error "TPNUM not defined"
#endif

#if TPNUM == 0
  #define TP_ADDR I2CCtrl::TPL_ADDR
#else
  #define TP_ADDR I2CCtrl::TPR_ADDR
#endif

MutualCapStateMachine sensor(COLS, ROWS);
cap_sensor_t nodes[ROWS * COLS];

volatile struct I2CTPParam params = {0, 3, 4, 2}; // ={PTC_GAIN_1, PTC_PRESC_DIV16_gc, 4, RSEL_VAL_50};
volatile bool params_changed = false;
uint8_t pin_x[] = {PIN_X0, PIN_X1, PIN_X2, PIN_X3, PIN_X4};
uint8_t pin_y[] = {PIN_Y0, PIN_Y1, PIN_Y2, PIN_Y3, PIN_Y4};
ptc_gain_t gain[] = {PTC_GAIN_1, PTC_GAIN_2, PTC_GAIN_4, PTC_GAIN_8, PTC_GAIN_16, PTC_GAIN_32};
ptc_presc_t prescale[] = {PTC_PRESC_DIV2_gc, PTC_PRESC_DIV4_gc, PTC_PRESC_DIV8_gc, PTC_PRESC_DIV16_gc,
  PTC_PRESC_DIV32_gc, PTC_PRESC_DIV64_gc, PTC_PRESC_DIV128_gc, PTC_PRESC_DIV256_gc};
uint8_t oversamples[] = {0, 1, 2, 3, 4, 5, 6};
ptc_rsel_t rsel[] = {RSEL_VAL_0, RSEL_VAL_20, RSEL_VAL_50, RSEL_VAL_70, RSEL_VAL_100, RSEL_VAL_200};

CircularBuffer dmsg;
bool isDebugMode = true;
uint8_t i2c_ctrl;
struct I2CMaxData msg;

#define CAL_NONE 0
#define CAL_ENTER 1
#define CAL_FINISH 2
uint8_t cal_mode = 0;

#if !defined(MILLIS_USE_TIMERNONE)

void WireRequestEvent(void) {
  switch(i2c_ctrl) {
    case I2CCtrl::GET_TPVAL:
      {
      I2CTPData &tpdata = sensor.getTPData();
      Wire.write((uint8_t *)&tpdata, sizeof(I2CTPData));
      }
      break;

    case I2CCtrl::GET_TPRAWVAL:
      {
      I2CTPRawData *rawdata = sensor.getTPRawData();
      Wire.write((uint8_t *)rawdata, sizeof(I2CTPRawData));
      /*
      for(uint8_t i = 0; i < sizeof(I2CTPRawData); i++) {
        dmsg.print((int)(*((uint8_t *)&rawdata + i)));
        dmsg.print('\n');
      }
        */
      if(isDebugMode) dmsg.print("GET_TPRAWVAL\n");
      }
      break;

    case I2CCtrl::GET_TPPARAM:
      params.deadzone_x = (uint16_t)(sensor.getDeadzoneX()*10);
      params.deadzone_y = (uint16_t)(sensor.getDeadzoneY()*10);
      Wire.write((uint8_t *)&params, sizeof(params));
      if(isDebugMode) dmsg.print("GET_TPPARAM\n");
      break;

    case I2CCtrl::GET_TPMSG:
      msg.len = dmsg.copy(msg.data, sizeof(msg.data));
      Wire.write((uint8_t *)&msg, sizeof(msg));
      break;

    case I2CCtrl::CALIBRATION_MODE_ENTER:
      /*
      if(cal_mode == CAL_NONE) {
        cal_mode = CAL_ENTER;
        if(isDebugMode) {
          dmsg.print(TP_ADDR);
          dmsg.print("[D] CAL ENTER\n");
        }
      }
      */
      break;

    case I2CCtrl::CALIBRATION_MODE_EXIT:
      /*
      if(cal_mode == CAL_ENTER) {
        cal_mode = CAL_FINISH;
        if(isDebugMode) {
          dmsg.print(TP_ADDR);
          dmsg.print("[D] CAL FINISH\n");
        }
      }
      */
      break;

    case I2CCtrl::GET_VERSION:
      Wire.write(setI2CVersionInfo(VERSION_MAJOR, VERSION_MINOR, VERSION_PATCH, TPNUM), sizeof(I2CVersionInfo));
      break;

    case I2CCtrl::RESET:
      ResetViaSoftware();
      break;
  }

  i2c_ctrl = I2CCtrl::GET_TPVAL;
}

void WireReceiveEvent(int n) {
  if(n < 1) {
    return;
  }
  i2c_ctrl = Wire.read();
  if(i2c_ctrl == I2CCtrl::SET_TPPARAM) {
    uint8_t *ptr = (uint8_t *)&params;
    for(uint8_t i = 0; i < sizeof(struct I2CTPParam); i++) {
      ptr[i] = Wire.read();
    }
    sensor.setDeadzone(params.deadzone_x/10.0f, params.deadzone_y/10.0f);
    dmsg.print("SET_TPPARAM: x=");
    dmsg.print(params.deadzone_x);
    dmsg.print('/');
    dmsg.print(sensor.getDeadzoneX());
    dmsg.print(", y=");
    dmsg.print(params.deadzone_y);
    dmsg.print('/');
    dmsg.print(sensor.getDeadzoneY());
    dmsg.print('\n');
    params_changed = true;
  } else if(i2c_ctrl == I2CCtrl::SET_DEBUG) {
    isDebugMode = (Wire.read() ? true : false);
    dmsg.print("SET_DEBUG ");
    dmsg.print(isDebugMode ? "ON\n" : "OFF\n");
  }
  while(Wire.available()) { Wire.read(); }
}

void setParams() {
  uint8_t node_num = 0;
  for(int8_t y = 0; y < ROWS; y++) {
    for(int8_t x = 0; x < COLS; x++) {
      ptc_node_set_gain(&nodes[node_num], gain[params.gain]);
      ptc_node_set_prescaler(&nodes[node_num], prescale[params.prescale]);
      ptc_node_set_oversamples(&nodes[node_num], oversamples[params.oversamples]);
      ptc_node_set_resistor(&nodes[node_num], rsel[params.rsel]);
      node_num++;
    }
  }
}

void setup() {
  float x, y;
  usersigDeadzoneRead(x, y);
  sensor.setDeadzone(x, y);
  dmsg.print(TP_ADDR);
  dmsg.print("[D] Read deadzone: x=");
  dmsg.print(sensor.getDeadzoneX());
  dmsg.print(", y=");
  dmsg.print(sensor.getDeadzoneY());
  dmsg.print('\n');

  Wire.onRequest(WireRequestEvent);
  Wire.onReceive(WireReceiveEvent);
  Wire.swap(1); // set SDA/SCL pins to PA1/PA2
  Wire.begin(TP_ADDR, true);

  uint8_t node_num = 0;
  //dmsg.print("addnode/PIN_TO_PTC(x)/PIN_TO_PTC(y)\n");
  for(int8_t y = 0; y < ROWS; y++) {
    for(int8_t x = 0; x < COLS; x++) {
      ptc_add_mutualcap_node(&nodes[node_num], PIN_TO_PTC(pin_x[x]), PIN_TO_PTC(pin_y[y]));
      //dmsg.print(ptc_add_mutualcap_node(&nodes[node_num], PIN_TO_PTC(pin_x[x]), PIN_TO_PTC(pin_y[y])));
      //dmsg.print('/');
      //dmsg.print(PIN_TO_PTC(pin_x[x]));
      //dmsg.print('/');
      //dmsg.print(PIN_TO_PTC(pin_y[y]));
      //dmsg.print(' ');
      node_num++;
    }
    //dmsg.print('\n');
  }

  //while(!params_changed) {}
  setParams();
}

unsigned long period = 0;
void loop() {
  unsigned long now = millis();
  ptc_process(now);

  switch(cal_mode) {
    case CAL_ENTER:
      sensor.calibrationEMA(now);
      return;

    case CAL_FINISH:
      sensor.finishCalibrationEMA();
      cal_mode = CAL_NONE;
      if(isDebugMode) {
        dmsg.print("[D] deadzone, x=");
        dmsg.print(sensor.getDeadzoneX());
        dmsg.print(", y=");
        dmsg.print(sensor.getDeadzoneY());
        dmsg.print('\n');
      }
      break;

    default:
      sensor.process(now);
  }
}

void ptc_event_cb_touch(const ptc_cb_event_t eventType, cap_sensor_t *node) {
  if(isDebugMode) {
    if(PTC_CB_EVENT_TOUCH_DETECT == eventType) {
      dmsg.print("touched:");
      dmsg.print(ptc_get_node_id(node));
      dmsg.print('\n');
    } else if (PTC_CB_EVENT_TOUCH_RELEASE == eventType) {
      dmsg.print("released:");
      dmsg.print(ptc_get_node_id(node));
      dmsg.print('\n');
    }
  }
}

void ptc_event_cb_conversion(const ptc_cb_event_t eventType, cap_sensor_t *node) {
  if(eventType != PTC_CB_EVENT_CONV_MUTUAL_CMPL) return;

  //if(isDebugMode) dmsg.print("conversion\n");
  uint8_t node_num = 0;
  for(int8_t y = 0; y < ROWS; y++) {
    for(int8_t x = 0; x < COLS; x++) {
      cap_sensor_t *n = &nodes[node_num++];
      sensor.setState(x, y, ptc_get_node_touched(n), ptc_get_node_delta(n));
    }
  }
}

void ptc_event_cb_calibration(const ptc_cb_event_t eventType, cap_sensor_t *node)  {
  if (PTC_CB_EVENT_ERR_CALIB_LOW == eventType) {
    dmsg.print("too low ");
    dmsg.print(ptc_get_node_id(node));
    dmsg.print('\n');
  } else if (PTC_CB_EVENT_ERR_CALIB_HIGH == eventType) {
    dmsg.print("too high ");
    dmsg.print(ptc_get_node_id(node));
    dmsg.print('\n');
  } else if (PTC_CB_EVENT_ERR_CALIB_TO == eventType) {
    dmsg.print("timeout ");
    dmsg.print(ptc_get_node_id(node));
    dmsg.print('\n');
  } else {
    //dmsg.print("Calib Successful.");
  }
}

void ptc_event_cb_error(const ptc_cb_event_t eventType, cap_sensor_t *node)  {
  dmsg.print("cb_error: type=");
  dmsg.print(eventType, HEX);
  dmsg.print(" Node: ");
  dmsg.print(ptc_get_node_id(node));
  dmsg.print('\n');
}

#else
#error "MILLIS_USE_TIMERNONE must be defined to use this code."
#endif
