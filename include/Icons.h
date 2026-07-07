#ifndef ICONS_H
#define ICONS_H

#include <Arduino.h>

// 8x8 monochrome icons (LSB left)

constexpr uint8_t ICON_PLAY[] PROGMEM = {
    0b00011000,
    0b00011100,
    0b00011110,
    0b00011111,
    0b00011111,
    0b00011110,
    0b00011100,
    0b00011000
};

constexpr uint8_t ICON_PAUSE[] PROGMEM = {
    0b00110011,
    0b00110011,
    0b00110011,
    0b00110011,
    0b00110011,
    0b00110011,
    0b00110011,
    0b00110011
};

constexpr uint8_t ICON_STOP[] PROGMEM = {
    0b00111100,
    0b00111100,
    0b00111100,
    0b00111100,
    0b00111100,
    0b00111100,
    0b00111100,
    0b00000000
};

constexpr uint8_t ICON_REPEAT_NONE[] PROGMEM = {
    0b00000000,
    0b01111110,
    0b01000010,
    0b01011010,
    0b01000010,
    0b01000010,
    0b01111110,
    0b00000000
};

constexpr uint8_t ICON_REPEAT_ONE[] PROGMEM = {
    0b00011000,
    0b00111000,
    0b00011000,
    0b00011000,
    0b00011000,
    0b00011000,
    0b00111100,
    0b00000000
};

constexpr uint8_t ICON_REPEAT_ALL[] PROGMEM = {
    0b01000010,
    0b01100110,
    0b00111100,
    0b00011000,
    0b00111100,
    0b01100110,
    0b01000010,
    0b00000000
};

constexpr uint8_t ICON_FOLDER[] PROGMEM = {
    0b00000000,
    0b00111100,
    0b01111110,
    0b01100000,
    0b01111110,
    0b01111110,
    0b01111110,
    0b00000000
};

constexpr uint8_t ICON_MUSIC[] PROGMEM = {
    0b00001100,
    0b00001110,
    0b00001101,
    0b00001100,
    0b00111100,
    0b01111100,
    0b01111000,
    0b00110000
};

#endif // ICONS_H