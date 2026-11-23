#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#include "UC8253-Driver/UC8253.hpp"

/* Pin definitions */
#define EPD_CS	16
#define SD_CS	3

#define SDA		17
#define MOSI	SDA
#define MISO	19
#define SCL		18
#define DC		15
#define RES		7
#define BUSY	6

#define BUTTON_1	1
#define BUTTON_2	2
#define BUTTON_3	12
#define BUTTON_4	41

#define LEFT 	BUTTON_1
#define RIGHT	BUTTON_2
#define CONFIRM BUTTON_3
#define CANCEL	BUTTON_4

#define WIDTH 		240
#define HEIGHT 		416

void loop(void) {

}

void setup(void) {

}
