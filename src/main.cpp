#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <string>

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

/* Remap this here, don't remap the above*/
#define LEFT_BTN 	BUTTON_1
#define RIGHT_BTN	BUTTON_2
#define CONFIRM_BTN BUTTON_3

#define WIDTH 		240
#define HEIGHT 		416
#define PARTIAL_COUNT 5

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			Serial.println(FAILMSG);\
			while (1) delay(1000);\
		}\
	} while (0)

typedef enum {BOOK, MENU, BAR} state_t;

UC8253 *scr = new UC8253(EP_SCK, EP_SDA, EP_RES, EP_DC, EP_CS, EP_BUSY, WIDTH, HEIGHT);
SPIClass sdSPI(FSPI);

struct meta_t {
	File working_dir;
	uint8_t working_dir_count;
	state_t state;
} m;

void bufpush(uint8_t value);
void bufadd1(void);
void bufadd2(void);
void bufadd3(void);
uint8_t bufpop(void);
uint8_t cd(const char *dir);
void refresh(const uint8_t force);
void sleepMode(void);
void draw_menu_dir(const char *dir, const uint8_t highlight);

#define INPUT_BUF_LEN 8
static uint8_t buf[INPUT_BUF_LEN]={255,255,255,255,255,255,255,255};
static size_t bufhead, buftail;
void bufpush(uint8_t value) {
	/* Cannibalize the last input */
	if ((buftail+1)%INPUT_BUF_LEN == bufhead) {
		buf[(buftail)%INPUT_BUF_LEN]=value;
	} else {
		buf[(buftail++)%INPUT_BUF_LEN]=value;
	}
}

#define DEBOUNCE_THRESHOLD 125
void bufadd1(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(1);
		oldtime=newtime;
	}
}
void bufadd2(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(2);
		oldtime=newtime;
	}
}
void bufadd3(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(3);
		oldtime=newtime;
	}
}

uint8_t bufpop(void) {
	uint8_t opt;
	/* empty q*/
	if ((bufhead+1)%INPUT_BUF_LEN > buftail) {
		return -1;
	}
	opt=buf[(bufhead)%INPUT_BUF_LEN];
	buf[(bufhead++)%INPUT_BUF_LEN]=-1;
	return opt;
}

void sleepMode(void) {
	sdSPI.end();
	FAIL_DELAY(scr->end(), "screen sleep failed");
}

void refresh(const uint8_t force=0) {
	static uint8_t partial_count=0;
	if ((partial_count)==PARTIAL_COUNT || !!force) {
		scr->setrefreshMode(FULL);
		partial_count=0;
	} else {
		scr->setrefreshMode(FASTPARTIAL);
	}
	partial_count++;
	FAIL_DELAY(scr->sendfb(), "Send FB failed");
	scr->setrefreshMode(FASTPARTIAL);
}

void draw_menu_dir(const char *dir, const uint8_t highlight) {
	static char filename[(WIDTH>>3)-3];
	char c;
	int i=0;
	File d=SD.open(dir), f;

	if (!d.available() || !d.isDirectory()) {
		/* TODO: warn menu system*/
		return;
	}
	f=d.openNextFile();

	if (i==highlight) {
		scr->printf(0, i*8, WHITE, (char *)"../");
	} else {
		scr->printf(0, i*8, BLACK, (char *)"../");
	}
	i++;

	while (true) {
		if (!f) break;
		memset(filename, ' ', (WIDTH>>3)-3);
		memcpy(filename, f.name(), min(strlen(f.name()), (unsigned int)(WIDTH>>3)-3));
		if (i==highlight) {
			scr->printf(0, i*8, WHITE, (char *)"%s", filename);
		} else {
			scr->printf(0, i*8, BLACK, (char *)"%s", filename);
		}
		f=d.openNextFile();
		i++;
	}
	d.close();
	FAIL_DELAY(scr->sendfb(), "send fb failed");
}

uint8_t cd(const char *dir) {
	/* check dir here*/
	uint8_t folder_count;
	File tmp=SD.open(dir);
	if (tmp.isDirectory()) {
		while (tmp.openNextFile()) folder_count++;
		tmp.close();
		m.working_dir_count=folder_count;
		m.working_dir=SD.open(dir);
		Serial.printf("abc");
		return 1;
	} else {
		Serial.printf("def");
		return 0;
	}
}

void setup(void) {
	pinMode(BUTTON_1, INPUT_PULLUP);
	pinMode(BUTTON_2, INPUT_PULLUP);
	pinMode(BUTTON_3, INPUT_PULLUP);

	attachInterrupt(digitalPinToInterrupt(BUTTON_1), bufadd1, RISING);
	attachInterrupt(digitalPinToInterrupt(BUTTON_2), bufadd2, RISING);
	attachInterrupt(digitalPinToInterrupt(BUTTON_3), bufadd3, RISING);

	pinMode(SD_CS, OUTPUT);
	digitalWrite(SD_CS, HIGH);

	Serial.begin(115200);
	delay(3000);

	sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
	FAIL_DELAY(SD.begin(SD_CS, sdSPI, 100000), "SD INIT failed");

	FAIL_DELAY(scr->begin(), "Screen INIT failed");
	File tmp=SD.open("/");
	while (true) Serial.printf("%d, %d", tmp.available(), tmp.isDirectory());

	//FAIL_DELAY(cd("/"), "Root not found or is not a dir");
	m.state=MENU;

	int highlight;

	//int i=0;
	//File d=SD.open(m.working_dir.name()), f;
	//f=d.openNextFile();

	//scr->printf(0, i*8, WHITE, (char *)"../");

	while (1)Serial.println("123");
	//draw_menu_dir(m.working_dir.name(), 0);

	scr->setUpsideDown(1);
	scr->setrefreshMode(FULL);
}

void loop(void) {
	uint8_t nextInput;

	/* MENU */
	static uint8_t selected=0;

	nextInput=bufpop();
	switch (m.state) {
		case MENU:
			switch (nextInput) {
				case LEFT_BTN:
					selected--;
					if (selected==-1) {
						selected=m.working_dir_count;
					}
					break;
				case RIGHT_BTN:
					selected++;
					if (selected==m.working_dir_count) {
						selected=0;
					}
					break;
				case CONFIRM_BTN:
					break;
				default:
					break;
			}
			draw_menu_dir(m.working_dir.name(), selected);
			scr->sendfb();
			break;
		case BOOK:
			break;
		case BAR:
			break;
		default:
			break;
	}
}
