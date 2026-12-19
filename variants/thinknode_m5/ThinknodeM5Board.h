#pragma once

#include <Arduino.h>
#include <helpers/RefCountedDigitalPin.h>
#include <helpers/ESP32Board.h>
#include <PCA9557.h>

extern PCA9557 expander;

// Expander pins named after Meshtastic's ThinkNode M5 variant: pin 2 powers the LED
// supply, pin 3 is the red LED. Stock MeshCore leaves both unconfigured (inputs).
#define EXP_PIN_LED_PWR  (2)
#define EXP_PIN_LED_RED  (3)

class ThinknodeM5Board : public ESP32Board {

public:

  void begin();
  uint16_t getBattMilliVolts() override;
  const char* getManufacturerName() const override ;

  void onBeforeTransmit() override {
    if (ledsEnabled()) expander.digitalWrite(EXP_PIN_LED, HIGH);   // turn TX LED on
  }
  void onAfterTransmit() override {
    expander.digitalWrite(EXP_PIN_LED, LOW);   // turn TX LED off
  }
  void onLedsEnabledChanged(bool enabled) override {
    if (!enabled) {
      expander.digitalWrite(EXP_PIN_LED, LOW);   // blue LED is on the I2C expander
      // drive the LED supply and red LED low (level set before output enable)
      expander.digitalWrite(EXP_PIN_LED_PWR, LOW);
      expander.digitalWrite(EXP_PIN_LED_RED, LOW);
      expander.pinMode(EXP_PIN_LED_PWR, OUTPUT);
      expander.pinMode(EXP_PIN_LED_RED, OUTPUT);
    } else {
      // restore stock state: unconfigured inputs
      expander.pinMode(EXP_PIN_LED_PWR, INPUT);
      expander.pinMode(EXP_PIN_LED_RED, INPUT);
    }
  }
};