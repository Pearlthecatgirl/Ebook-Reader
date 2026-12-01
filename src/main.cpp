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
#define CONFIRM BUTTON_3

#define WIDTH 		240
#define HEIGHT 		416

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			Serial.println(FAILMSG);\
			while (1) delay(1000);\
		}\
	} while (0)

UC8253 *scr = new UC8253(EP_SCK, EP_SDA, EP_RES, EP_DC, EP_CS, EP_BUSY, WIDTH, HEIGHT);
SPIClass sdSPI(FSPI);

static const uint16_t barX=0, barY=0, barW=239, barH=10;
static const uint8_t file_icon[32*4] = {
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111110,0b00000000,0b00011111,0b11111111,
	0b11111110,0b00000000,0b00001111,0b11111111,
	0b11111110,0b01111110,0b01000111,0b11111111,
	0b11111110,0b01111110,0b01100011,0b11111111,
	0b11111110,0b01111110,0b01110001,0b11111111,
	0b11111110,0b01111110,0b01111000,0b11111111,
	0b11111110,0b01111110,0b01111100,0b01111111,
	0b11111110,0b01111110,0b00000000,0b01111111,
	0b11111110,0b01111110,0b00000000,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b01111111,0b11111110,0b01111111,
	0b11111110,0b00000000,0b00000000,0b01111111,
	0b11111110,0b00000000,0b00000000,0b01111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
	0b11111111,0b11111111,0b11111111,0b11111111,
};

typedef enum {BOOK, MENU, BAR} state_t;

struct meta {
	uint64_t offset;
	File working_dir, open_file; /*Working directory */
	uint8_t partial_refresh_count, next_state, working_dir_count;
	state_t state;
} m;

void draw_menu_dir(const char *dir);
void draw_menu_dir(const char *dir, const uint8_t highlight);
void draw_menu_dir(const char *dir);

void sleepMode(void) {
	sdSPI.end();
	FAIL_DELAY(scr->end(), "screen sleep failed");
}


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

#define PARTIAL_COUNT 5
void refresh(uint8_t force=0) {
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

void drawBar(void) {
	scr->rect(barX, barY, barX+barW, barY+barH, WHITE, true); /* Clear */
	scr->rect(barX, barY, barX+barW, barY+barH, BLACK, false); /* Clear */
	scr->printf(barX+2, barY+2, BLACK, (char *)"Battery:%d%c", 100, '%');
}

void bar(void) {
	m.next_state=0;

	while (!m.next_state) {
		drawBar();
		while (true) {
			delay(100);
		}
	}
}

void loop(void){
	uint8_t i, nextinput;

	/* Menu */
	static uint8_t selected_file=0;
	state_t tmp;

	delay(1500);
	//while (true) {
	//	delay(500);
	//	for (i=0;i<INPUT_BUF_LEN;i++) Serial.printf("%d ", buf[i]);
	//	Serial.printf("\n\n");
	//}

	switch (m.state) {
		case MENU:
			nextinput=bufpop();
			switch (tmp) {
				case LEFT_BTN:
					selected_file--;
					if (selected_file==-1) {
						selected_file=m.working_dir_count;
					}
					break;
				case RIGHT_BTN:
					selected_file++;
					if (selected_file==m.working_dir_count) {
						selected_file=0;
					}
					break;
				case CONFIRM:
					break;
				default:
					break;
			}
			draw_menu_dir(m.working_dir.name(), m.working_dir_count);
			break;
		default:
			break;
	}
	FAIL_DELAY(scr->sendfb(), "Send fb failed");
}

void draw_menu_dir(const char *dir) {
	static char filename[(WIDTH>>3)-3];
	char c;
	int i=0;
	File d=SD.open(dir);
	File f=d.openNextFile();

	scr->printf(0, i*8, BLACK, (char *)"../");
	i++;

	while (true) {
		if (!f) break;
		memset(filename, ' ', (WIDTH>>3)-3);
		memcpy(filename, f.name(), min(strlen(f.name()), (unsigned int)(WIDTH>>3)-3));
		scr->printf(0, i*8, BLACK, (char *)"%s", filename);
		f=d.openNextFile();
		i++;
	}
	d.close();
	FAIL_DELAY(scr->sendfb(), "send fb failed");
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

void cd(char *filepath) {
	uint8_t ret=0;
	File tmp=SD.open(filepath);
	if (tmp.available() && tmp.isDirectory()) {
		while (tmp.openNextFile()) ret++;
		tmp.close();
		m.working_dir_count=ret;
		m.working_dir=SD.open(filepath);
	} else {
		return;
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

	scr->setUpsideDown(1);
	scr->setrefreshMode(FULL);

	/* Opening a file subroutine*/
	char *filepath="/";

	cd((char *)"/");

	//draw_menu_dir((char *)"/", 0);
	//while (1);;

	//scr->printf(0, 0, BLACK, (char *)"1234567890!@#$%^&*()-_=+[]{}|\\//?><,.;:'\"qwertyuiopasdfghjklzxcvbnm QWERTYUIOPASDFGHJKLZXCVBNM");
	//scr->printf(0, 0, BLACK, lit1);
	FAIL_DELAY(scr->sendfb(), "Send FB failed");

	Serial.print("initialized");
}


