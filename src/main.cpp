#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <string>

using namespace std;

/* Driver */
#include "UC8253-Driver-V2/UC8253.hpp"
#include "UC8253-Driver-V2/fonts.hpp"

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
#define LEFT_BTN 	BUTTON_2
#define RIGHT_BTN	BUTTON_1
#define CONFIRM_BTN BUTTON_3

#define WIDTH 		240
#define HEIGHT 		416
#define EP_BAUD 115200
#define SPI_MAX_W_SPEED 20000000
#define SPI_DATA_ORDER	MSBFIRST
#define SPI_DATAMODE	SPI_MODE0

#define PARTIAL_COUNT 5

#define MAX_WORKING_PATH_LEN 256
#define INPUT_QUEUE_SIZE 8

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			if (!Serial) Serial.begin(115200);\
			while (1) {\
				Serial.printf("%s\n",FAILMSG);\
				delay(1000);\
			} \
		}\
	} while (0)

typedef enum {BOOK, MENU, BAR} state_t;
struct meta_t {
	char working_path[MAX_WORKING_PATH_LEN];
	size_t working_path_len;

	File working_dir;
	uint8_t working_dir_count;
	state_t state;
} m;

UC8253 *scr=new UC8253(EP_SDA, EP_SCK, EP_CS, EP_DC, EP_RES, EP_BUSY, WIDTH, HEIGHT, EP_BAUD, new SPIClass(HSPI));
SPIClass sdSPI(FSPI);

#define INPUT_BUF_LEN 8
static uint8_t buf[INPUT_BUF_LEN];
static size_t bufhead, buftail;
void bufpush(uint8_t value) {
	/* Cannibalize the last input */
	if ((buftail+1)%INPUT_BUF_LEN == bufhead) {
		buf[(buftail)%INPUT_BUF_LEN]=value;
	} else {
		buf[(buftail++)%INPUT_BUF_LEN]=value;
	}
}

#define DEBOUNCE_THRESHOLD 100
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




void setup(void);
//uint8_t menu(void);
void loop(void);

void setup(void) {
	/* test for rotations */
	Serial.begin(115200);
	delay(1000);
	
	attachInterrupt(digitalPinToInterrupt(LEFT_BTN), iq_add_left, RISING);
	attachInterrupt(digitalPinToInterrupt(RIGHT_BTN), iq_add_right, RISING);
	attachInterrupt(digitalPinToInterrupt(CONFIRM_BTN), iq_add_conf, RISING);



	input_q_head=0;
	input_q_tail=0;

	pinMode(LEFT_BTN, INPUT_PULLUP);
	pinMode(RIGHT_BTN, INPUT_PULLUP);
	pinMode(CONFIRM_BTN, INPUT_PULLUP);

	sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

	FAIL_DELAY(scr->start(SPISettings(SPI_MAX_W_SPEED, SPI_DATA_ORDER, SPI_DATAMODE)), "start\n");
	FAIL_DELAY(SD.begin(SD_CS, sdSPI, 100000), "SD INIT failed");

	delay(3000);
	scr->set_upside_down(true); 
	scr->set_rotated(true);

}

uint8_t menu(void) {
	static int selected=0, time=0;
	static bool changed=false;

	char *filepath="/";
	const size_t paddingsize=2;
	int i=0, page_max=0;
	File next;

	if (changed && time > 15) {
		FAIL_DELAY(scr->clear(), "Clear\n");
		time=0;
	}

	strncpy(m.working_path, filepath, strlen(filepath));
	m.working_path_len=1;
	m.working_dir=SD.open(m.working_path);

	next=m.working_dir.openNextFile();
	while (next) {
		next=m.working_dir.openNextFile();
		page_max++;
	}
	m.working_dir.close();

	m.working_dir=SD.open(m.working_path);
	next=m.working_dir.openNextFile();
	scr->nprintf(HEIGHT-1, 0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s/", m.working_dir.name()); /* Title */
	while (next) {
		if (selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		next=m.working_dir.openNextFile();
		i++;
	}
	if (selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
	else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
	/* */

	if (changed) {
		FAIL_DELAY(scr->partial_refresh(), "ref");
		time++;
	}
	changed=false;

	if (digitalRead(LEFT_BTN)==LOW) {
		selected--;
		changed=true;
		Serial.printf("left\n");
	}
	if (digitalRead(RIGHT_BTN)==LOW) {
		selected++;
		changed=true;
		Serial.printf("right\n");
	}
	if (selected>page_max) selected=0;
	if (selected<0) selected=page_max;
}

void loop(void) {

}


