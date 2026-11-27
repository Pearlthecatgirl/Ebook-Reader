#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <string.h>

using namespace std;

/* Driver */
#include "UC8253-Driver/UC8253.hpp"

/* EP display, can share SPI bus*/
#define EP_BUSY 1
#define EP_RES	2
#define EP_DC	42
#define EP_CS	41
#define EP_SCK	40
#define EP_SDA	39

/* SD must have its own bus bc SD MISO not releasing hardware issue */
#define SD_CS	10
#define SD_SCK	12
#define SD_MISO	13
#define SD_MOSI 11

/* Don't remap this*/
#define BUTTON_1	9
#define BUTTON_2	46
#define BUTTON_3	3
#define BUTTON_4	8

/* Remap this here, don't remap the above*/
#define LEFT 	BUTTON_1
#define RIGHT	BUTTON_2
#define CONFIRM BUTTON_3
#define CANCEL	BUTTON_4

#define WIDTH 		240
#define HEIGHT 		416

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			Serial.println(FAILMSG);\
			while (1) delay(1000);\
		}\
	} while (0)

static const uint16_t barX=0;
static const uint16_t barY=0;
static const uint16_t barH=0;
static const uint16_t barW=0;

UC8253 *scr = new UC8253(EP_SCK, EP_SDA, EP_RES, EP_DC, EP_CS, EP_BUSY, WIDTH, HEIGHT);
SPIClass sdSPI(FSPI);

enum state_t {BOOK, MENU, BAR} state;

struct meta {
	uint64_t offset;
	string wd; /*Working directory */
	uint8_t partial_refresh_count;
} m;

void sleepMode(void) {
	sdSPI.end();
	FAIL_DELAY(scr->end(), "screen sleep failed");
}

volatile uint32_t c;
void IRAM_ATTR counter(void) {
	c++;
}

void drawMenu(void) {

}

void drawBar(void) {
	scr->setRAMStartStop();


}

void setup(void) {
	pinMode(BUTTON_1, INPUT);
	pinMode(BUTTON_2, INPUT);
	pinMode(BUTTON_3, INPUT);
	pinMode(BUTTON_4, INPUT);

	attachInterrupt(digitalPinToInterrupt(BUTTON_1), counter, HIGH);

	File root, file;

	pinMode(SD_CS, OUTPUT);
	digitalWrite(SD_CS, HIGH);

	Serial.begin(115200);
	delay(3000);

	sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

	Serial.println("start");
	FAIL_DELAY(SD.begin(SD_CS, sdSPI, 100000), "SD INIT failed");
	FAIL_DELAY(scr->begin(), "Screen INIT failed");

	scr->setfb(0xff);
	scr->print(0, 0, (char *)"Hello World");
	scr->setrefreshMode(FULL);
	FAIL_DELAY(scr->sendfb(), "Send FB failed");

	root=SD.open("/");
	file=root.openNextFile();
}

void loop(void) {
	Serial.printf("%d\n", c);
	delay(500);
}

//void setup(void) {
//	Serial.begin(115200);
//	delay(1000);
//
//	char name[WIDTH>>3];
//	size_t size;
//
//	SPIClass sdSPI(FSPI);
//	sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
//
//	if (!SD.begin(SD_CS, sdSPI, 100000)) {
//		Serial.print("SD INIT failed");
//		while (true) delay(100);
//	}
//
//	File root=SD.open("/"), file;
//	file=root.openNextFile();
//
//	if (!file) {
//		Serial.println("empty file/doesn't exist?");
//		while (1) delay(1000);
//	}
//	Serial.print("one");
//
//	memcpy(name, file.name(), WIDTH>>3);
//	size=file.size();
//
//	sdSPI.end();
//
//	if (!scr->begin()) {
//		Serial.println("begin failed");
//		while (1) delay(1000);
//	}
//	Serial.println("Initialisation finished");
//
//	scr->setfb(0xff);
//	//scr->print(0, 0, (char *)"hello\nworld!");
//	scr->print(0, 0, name);
//
//	scr->setrefreshMode(FULL);
//	if (!scr->sendfb()) {
//		Serial.println("begin failed");
//		while (1) delay(1000);
//	}
//	Serial.println("refreshed");
//
//	if (!scr->end()) {
//		Serial.println("sleep failed");
//		while (1) delay(100);
//
//	}
//	Serial.println("sleeping");
//}


