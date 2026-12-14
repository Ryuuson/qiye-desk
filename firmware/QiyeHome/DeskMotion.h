#pragma once
#include <Wire.h>
#include <SensorQMI8658.hpp>
#include "MotionGesture.h"
#include <driver/gpio.h>

namespace desk_motion {
// Adapt Waveshare's 02_qmi8658_example to the Wire bus shared by touch and RTC.
// This board acknowledges 0x6B. Match the STOP between write/read used by SensorLib.
static constexpr uint8_t address=QMI8658_L_SLAVE_ADDRESS;
static int id6b, ctrl7=-1;
static const char *stage="probe";
// Report idle SDA/SCL levels and Wire return codes (0 = ACK) without changing registers.
static char boot[10][64];
static unsigned checks;
static bool checkpoint(const char *name) {
    const int sda=gpio_get_level(GPIO_NUM_8), scl=gpio_get_level(GPIO_NUM_7);
    auto probe=[](uint8_t addr) {
        Wire.beginTransmission(addr);
        return Wire.endTransmission();
    };
    const int tca=probe(0x20), rtc=probe(0x51), imu=probe(0x6b), touch=probe(0x3b);
    snprintf(boot[checks++],64,"%s SDA%d SCL%d TCA%d RTC%d IMU%d TP%d",name,sda,scl,tca,rtc,imu,touch);
    return !tca || !rtc || !imu || !touch;
}
static void restartWire() {
    Wire.end();
    delay(10);
    // I2C bus clear: release SDA, clock out a partial byte and issue STOP.
    pinMode(8,INPUT_PULLUP);
    if (!digitalRead(8)) {
        pinMode(7,OUTPUT_OPEN_DRAIN);
        digitalWrite(7,HIGH);
        delayMicroseconds(10);
        for (int i=0;i<9 && !digitalRead(8) && digitalRead(7);i++) {
            digitalWrite(7,LOW); delayMicroseconds(10);
            digitalWrite(7,HIGH); delayMicroseconds(10);
        }
        if (digitalRead(7) && digitalRead(8)) {
            digitalWrite(7,LOW);
            pinMode(8,OUTPUT_OPEN_DRAIN);
            digitalWrite(8,LOW); delayMicroseconds(10);
            digitalWrite(7,HIGH); delayMicroseconds(10);
            digitalWrite(8,HIGH); delayMicroseconds(10);
        }
    }
    Wire.begin(8,7,100000);
    delay(10);
}
static bool readBurst(uint8_t addr, uint8_t reg, uint8_t *dst, size_t count) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission() || Wire.requestFrom(addr,count)!=count) return false;
    for (size_t i=0;i<count;i++) dst[i]=Wire.read();
    return true;
}
static int regAt(uint8_t addr,uint8_t reg) {
    uint8_t value;
    return readBurst(addr,reg,&value,1) ? value : -1;
}
static unsigned recovered;
static int lastValue;
static bool configure(const char *name,uint8_t reg,uint8_t value) {
    stage=name;
    for (int attempt=0;attempt<2;attempt++) {
        lastValue=regAt(address,reg);
        if (lastValue==value) return true;
        if (lastValue>=0) {
            Wire.beginTransmission(address);
            Wire.write(reg);
            Wire.write(value);
            int status=Wire.endTransmission();
            delay(5);
            if (!status && gpio_get_level(GPIO_NUM_8)) {
                lastValue=regAt(address,reg);
                if (lastValue==value) return true;
            }
        }
        // A configuration write on the 3.5B can leave SDA held low.
        // Restore the shared controller before reading back or retrying.
        recovered |= 1u<<reg;
        restartWire();
    }
    lastValue=regAt(address,reg);
    return lastValue==value;
}
static bool accelEnabled, gyroEnabled;
static bool readError;
static Gesture gesture;
static bool recording;
static unsigned sampleErrors;
static unsigned reads;
static uint32_t recordStart;
static void begin() {
    id6b=regAt(address,0);
    if (id6b!=5) return;
    // Normal standby instead of a chip reset on the shared bus.
    if (!configure("standby",8,0)) return;
    delay(10);
    // Auto increment, ±4 g, ±512 dps, paired 112 Hz ODR.
    // Leave CTRL5 alone: this unit held SDA low during filter configuration.
    if (!configure("increment",2,0x40) || !configure("accel",3,0x16) ||
        !configure("gyro",4,0x56) || !configure("enable",8,3)) return;
    delay(80);
    stage="readback";
    ctrl7=regAt(address,8);
    accelEnabled=ctrl7>=0 && (ctrl7&1);
    gyroEnabled=ctrl7>=0 && (ctrl7&2);
    if (accelEnabled && gyroEnabled) stage="ready";
    Serial.printf("[QMI8658] addr=%02x accel=%d gyro=%d\n",address,accelEnabled,gyroEnabled);
}
static bool shook(uint32_t now) {
    static uint32_t last;
    static unsigned failures;
    if ((!accelEnabled && !gyroEnabled) || now-last < (failures>1 ? 500u : 12u)) return false;
    last=now;
    int16_t raw[6]={};
    // The BSP uses a combined transaction for the 12-byte sample.
    Wire.beginTransmission(address);
    Wire.write(0x35);
    readError=Wire.endTransmission(false) || Wire.requestFrom(address,sizeof(raw))!=sizeof(raw);
    if (!readError) {
        failures=0;
        for (auto &v:raw) {
            int lo=Wire.read();
            v=static_cast<int16_t>(lo | (Wire.read()<<8));
        }
        ++reads;
    } else {
        ++sampleErrors;
        if (++failures==1 && !gpio_get_level(GPIO_NUM_8)) restartWire();
    }
    const bool a=accelEnabled && !readError, g=gyroEnabled && !readError;
    const float ax=raw[0]/8192.f,ay=raw[1]/8192.f,az=raw[2]/8192.f;
    const float gx=raw[3]/64.f,gy=raw[4]/64.f,gz=raw[5]/64.f;
    if (recording)
        Serial.printf("IMU,%lu,%d,%d,%.4f,%.4f,%.4f,%.2f,%.2f,%.2f\n",
                      (unsigned long)(now-recordStart), a,g,ax,ay,az,gx,gy,gz);
    if (readError) return false;
    return gesture.sample(now,a?ax:0,a?ay:0,a?az:0,g?gx:0,g?gy:0,g?gz:0);
}
}
