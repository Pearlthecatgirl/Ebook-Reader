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
#define INPUT_QUEUE_SIZE 1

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
		//buf[(buftail)%INPUT_BUF_LEN]=value;
		buf[bufhead]=value;
	} else {
		buf[(buftail++)%INPUT_BUF_LEN]=value;
	}
}

#define DEBOUNCE_THRESHOLD 300
void iq_add_left(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(LEFT_BTN);
		oldtime=newtime;
	}
}
void iq_add_right(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(RIGHT_BTN);
		oldtime=newtime;
	}
}
void iq_add_conf(void) {
	static long oldtime=millis(), newtime;
	newtime=millis();
	if ((millis()-oldtime)>DEBOUNCE_THRESHOLD) {
		bufpush(CONFIRM_BTN);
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

	pinMode(LEFT_BTN, INPUT_PULLUP);
	pinMode(RIGHT_BTN, INPUT_PULLUP);
	pinMode(CONFIRM_BTN, INPUT_PULLUP);

	sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

	FAIL_DELAY(scr->start(SPISettings(SPI_MAX_W_SPEED, SPI_DATA_ORDER, SPI_DATAMODE)), "start\n");
	FAIL_DELAY(SD.begin(SD_CS, sdSPI, 100000), "SD INIT failed");

	delay(3000);
	scr->set_upside_down(true); 
	scr->set_rotated(true);

	m.state=MENU;
	memset(m.working_path, 0x00, MAX_WORKING_PATH_LEN);
	m.working_path[0]='/';
	m.working_path_len=1;
	m.working_dir=SD.open(m.working_path);

}

//uint8_t menu(void) {
//	static int selected=0, time=0;
//	static bool changed=false;
//
//	//char *filepath="/";
//	const size_t paddingsize=2;
//	int i=0, page_max=0;
//	File next;
//
//	if (changed && time > 15) {
//		FAIL_DELAY(scr->clear(), "Clear\n");
//		time=0;
//	}
//
//	strncpy(m.working_path, filepath, strlen(filepath));
//
//	next=m.working_dir.openNextFile();
//	while (next) {
//		next=m.working_dir.openNextFile();
//		page_max++;
//	}
//	m.working_dir.close();
//
//	m.working_dir=SD.open(m.working_path);
//	next=m.working_dir.openNextFile();
//	scr->nprintf(HEIGHT-1, 0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s/", m.working_dir.name()); /* Title */
//	while (next) {
//		if (selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
//		else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
//		next=m.working_dir.openNextFile();
//		i++;
//	}
//	if (selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
//	else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
//	/* */
//
//	if (changed) {
//		FAIL_DELAY(scr->partial_refresh(), "ref");
//		time++;
//	}
//	changed=false;
//
//	if (digitalRead(LEFT_BTN)==LOW) {
//		selected--;
//		changed=true;
//		Serial.printf("left\n");
//	}
//	if (digitalRead(RIGHT_BTN)==LOW) {
//		selected++;
//		changed=true;
//		Serial.printf("right\n");
//	}
//	if (selected>page_max) selected=0;
//	if (selected<0) selected=page_max;
//}

 /* UC8253 Supports 460 lines max ->  using 8px font, 460 ~= 58 lines, uint8_t be sufficient
 * */


size_t get_folder_count(void) {
	File next, top;
	size_t page_max=0;
		
	if (m.working_dir) m.working_dir.close();
	top=SD.open(m.working_path);

	next=top.openNextFile();
	while (next) {
		next=top.openNextFile();
		page_max++;
	}
	top.close();
	return page_max;
}


void menu_display(const uint8_t page_selected) {
	const uint8_t paddingsize=2;
	static uint8_t time=0;

	uint8_t i=0;
	File working_dir, next;
	if (m.working_dir) m.working_dir.close();
	working_dir=SD.open(m.working_path); /* defaults to / if failing */

	scr->printf(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s/", working_dir.name());
	next=working_dir.openNextFile();
	while (next) {
		if (page_selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		next=working_dir.openNextFile();
		i++;
	}
	if (page_selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
	else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");

	if (time > 15) {
		FAIL_DELAY(scr->full_refresh(), "Clear\n");
		time=0;
	} else {
		FAIL_DELAY(scr->partial_refresh(), "ref");
		time++;
	}

	working_dir.close();
}

void run(void) {
	/* Main */
	static uint8_t nextkey=255; /* Start at an end */
	static bool changed=false;
	static uint64_t cycles=0;
	/* Menu */
	static int menu_selected=0, menu_page_max=0;
	static bool menu_folder_changed=true;
	/* Bar */

	/* Book */

	if (true==menu_folder_changed) {
		menu_folder_changed=false;
		menu_page_max=get_folder_count();
	}

	if (cycles%30==0) {
		//Serial.printf("%d, %d, %d, %d, %d, %d, %d, %d\n", buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
	}
	nextkey=bufpop();
	switch(m.state) {
		case BOOK:
			break;
		case BAR:
			break;
		case MENU:
			if (LEFT_BTN==nextkey) {
				menu_selected--;
				changed=true;
				Serial.printf("left\n");
			} else if (RIGHT_BTN==nextkey) {
				menu_selected++;
				changed=true;
				Serial.printf("right\n");
			}
			//Serial.printf("1: %d, %d, %d\n", changed, menu_selected, menu_page_max);

			if (menu_selected>menu_page_max) menu_selected=0;
			if (menu_selected<0) menu_selected=menu_page_max;

			if (nextkey!=CONFIRM_BTN && changed==true) {
				Serial.printf("hi\n");
				/* This should probably close all files beforehand? */
				menu_display(menu_selected);
				changed=false;
			} else {

			}
			break;
		default:break;
	}
	delay(5);
	cycles++;
}

void loop(void) {
	run();
	//menu_display(0);
	//delay(3000);
	//menu_display(2);
	//delay(3000);
	//menu_display(2);
	//delay(3000);
	//menu_display(3);
	//delay(3000);
	//menu_display(4);
	//delay(3000);
	//menu_display(5);
	//delay(3000);
	//menu_display(6);
	//delay(3000);
	//menu_display(7);
	//while (true);;
}
