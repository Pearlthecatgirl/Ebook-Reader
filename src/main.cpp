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
#define EP_BAUD 9600
#define SPI_MAX_W_SPEED 20000000
#define SPI_DATA_ORDER	MSBFIRST
#define SPI_DATAMODE	SPI_MODE0

#define PARTIAL_COUNT 5

#define MAX_WORKING_PATH_LEN 256
#define INPUT_QUEUE_SIZE 1
#define MAX_PAGES 16
#define PAGE_SIZE ((WIDTH*HEIGHT)>>6)

#define FAIL_DELAY(TEST_STATEMENT, FAILMSG) \
	do {\
		if (!(TEST_STATEMENT)) {\
			if (!Serial) Serial.begin(EP_BAUD);\
			while (1) {\
				Serial.printf("%s, line(%d)\n",FAILMSG, __LINE__);\
				delay(1000);\
			} \
		}\
	} while (0)

typedef enum {BOOK, MENU, BAR} state_t;
struct meta_t {
	char working_path[MAX_WORKING_PATH_LEN];
	size_t working_path_len, nth_file_from_top;

	File working_dir, opened_file, meta_file, reader_meta;
	uint8_t working_dir_count;
	state_t state;

	size_t page_start[MAX_PAGES];
	int current_page;
	char (pages[PAGE_SIZE])[MAX_PAGES];
	
	//saveable_t instance;

} m;

typedef struct {
	/* Save the previous..? */
	char working_path[MAX_WORKING_PATH_LEN];
	size_t working_path_len, nth_file_from_top;

	size_t page_start;

} saveable_t;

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
	size_t i;
	/* test for rotations */
	Serial.begin(EP_BAUD);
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

	memset(m.page_start, 0x0, MAX_PAGES);
	for (i=0;i<MAX_PAGES;i++) memset(m.pages[i], (uint8_t)' ', PAGE_SIZE);

	delay(3000);
	scr->set_upside_down(true); 
	scr->set_rotated(true);

	m.state=MENU;
	memset(m.working_path, 0x00, MAX_WORKING_PATH_LEN);
	m.working_path[0]='/';
	m.working_path_len=1;

	m.meta_file=SD.open("/.meta_file");
	if (!m.meta_file) {
		Serial.printf("Meta file not found, creating a new meta file\n");
		m.meta_file=SD.open("/.meta_file", FILE_WRITE);
		m.meta_file.close(); 
	}
	m.reader_meta=SD.open("/.reader_meta");
	if (!m.reader_meta) {
		Serial.printf("Reader Meta file not found, creating a new meta file\n");
		m.reader_meta=SD.open("/.reader_meta", FILE_WRITE);
		m.reader_meta.close(); 
	}


	/* tmp remove everything below this */
	m.opened_file=SD.open("/1984.txt");
	scr->clear(0x00);
}

/* UC8253 Supports 460 lines max ->  using 8px font, 460 ~= 58 lines, uint8_t be sufficient
 * */
size_t get_folder_count(void) {
	File next, top;
	size_t page_max=0;

	//if (m.working_dir) m.working_dir.close();
	top=SD.open(m.working_path);

	next=top.openNextFile();
	while (next) {
		next=top.openNextFile();
		page_max++;
	}
	top.close();
	return page_max;
}

void scr_refresh_count(void) {
	static uint8_t time=0;

	if (time >= 5) {
		FAIL_DELAY(scr->full_refresh(), "full refresh\n");
		time=0;
	} else {
		FAIL_DELAY(scr->partial_refresh(), "ref");
		time++;
	}
}

void bar_display(const uint8_t bar_selected) {
	switch (bar_selected) {
		case 0:
			scr->printf(0, 	WIDTH-20+2, WHITE, FONT_SEL_F(pearlbasic, 16), 16, (const char *)" Exit ");
			scr->printf(6*16, WIDTH-20+2, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)" Close ");
			scr->nprintf(10, 13*16, WIDTH-20+2, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s", m.opened_file.name());
			break;
		case 1:
			scr->printf(0, 	WIDTH-20+2, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)" Exit ");
			scr->printf(6*16, WIDTH-20+2, WHITE, FONT_SEL_F(pearlbasic, 16), 16, (const char *)" Close ");
			scr->nprintf(10, 13*16, WIDTH-20+2, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s", m.opened_file.name());
			break;
		default:
			break;
	}

}

void menu_display(const uint8_t page_selected) {
	const uint8_t paddingsize=2;

	uint8_t i=0;
	File working_dir, next;
	//if (m.working_dir) m.working_dir.close();
	working_dir=SD.open(m.working_path); /* defaults to / if failing */

	scr->printf(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s/", working_dir.name());
	if (next) next.close();
	next=working_dir.openNextFile();
	while (next) {
		if (page_selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", next.name());
		if (next) next.close();
		next=working_dir.openNextFile();
		i++;
	}
	if (page_selected==i) scr->printf(0, (i+paddingsize)*8, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");
	else scr->printf(0, (i+paddingsize)*8, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"../");

	scr_refresh_count();

	working_dir.close();
}

size_t next(const size_t current, const bool reverse, uint16_t font_size) {
	static char pagebuf[PAGE_SIZE+1];
	size_t bw, bh, iw=0, ih=0;
	size_t opt=0, tmp=0, wordsize;
	char c='0', d=' ';
	bool new_word;

	if (scr->get_rotated()) {
		bw=HEIGHT/font_size;
		bh=WIDTH/font_size;
	} else {
		bw=WIDTH/font_size;
		bh=HEIGHT/font_size;
	}

	tmp=m.opened_file.position(); /* Save last state */
	if (!reverse) m.opened_file.seek(current);
	else m.opened_file.seek(current-PAGE_SIZE);

	memset(pagebuf, (uint8_t)' ', PAGE_SIZE); /* need to clear with space otherwise 0 will end early, anything else might show up */
	m.opened_file.readBytes(pagebuf, PAGE_SIZE);
	pagebuf[PAGE_SIZE]=(char)0; /* 0 index */

	/* Translate from full buffer (maximum) to page (including space formatting) */
	wordsize=0;
	new_word=true;
	while ((c=(reverse ? (*(pagebuf-opt++)) : (*(pagebuf+opt++))))!=0)  {
		if (c==' ' || c== '\n' || c=='\t' || c=='\r') {
			new_word=true;
			wordsize=0;
		} else {
			if (new_word) {
				d=(reverse ? *(pagebuf-wordsize):*(pagebuf+wordsize));
				while (d!=' ' && d!='\n' && d!='\r'&&d!='t'&&d!='\0') {
					d=(reverse ? *(pagebuf-wordsize):*(pagebuf+wordsize));
					wordsize++;
				}
				new_word=false;
			}
		}

		if (iw>=bw) {
			iw=0;
			ih++;
		}
		if (ih>=bh) goto end; /*end it all...*/
		/* between ascii ! and ascii ~ are normal , */
		if ((uint8_t)(c)>(uint8_t)' '&&(uint8_t)(c)<(uint8_t)'~') {
			if (wordsize+iw>=bw+1) {
				iw=0;
				ih++;
			} else {
				wordsize--;
				iw++;
			}
		}
		else {
			switch (c) {
				case'\r': /* uh oh, this might fuk shit upp, treat as newline for now..*/
					iw=0;
					break;
				case'\n':
					iw=0;
					ih++;
					break;
				case'\t': /*actually parse this later tho..*/
					iw+=2;
				default:
					iw++;
					break;
			}
		}
	}
end:
	/* restore the previous data? */
	m.opened_file.seek(tmp);
	return opt-1;
}

void run(void) {
	static bool newstate=true;
	static uint8_t nextkey;

	/* Menu stuff */
	static uint8_t menu_selected=0;

	/* Bar stuff */

	/* Book stuff */

	nextkey=bufpop();
	switch (m.state) {
		case MENU:
			switch (nextkey) {
				case LEFT_BTN:
					break;
				case RIGHT_BTN:
					break;
				case CONFIRM_BTN:
					break;
				default:break;
			}
			break;
		case BOOK:
			switch (nextkey) {
				case LEFT_BTN:
					break;
				case RIGHT_BTN:
					break;
				case CONFIRM_BTN:
					break;
				default:break;
			}
			break;
		case BAR:
			switch (nextkey) {
				case LEFT_BTN:
					break;
				case RIGHT_BTN:
					break;
				case CONFIRM_BTN:
					break;
				default:break;
			}
			break;
		default:
			break;
	}
}

/* State machine: transition table
 * some pseudo code to show the state transition table
 * MENU | Confirm (selected directory ? MENU : BOOK) 	| Left/Right (MENU)
 * BOOK | Confirm (BAR) 	| Left/Right (BOOK)
 * BAR	| Confirm (selected option is exit ? MENU : BOOK) 	| Left/Right (BAR) 
 * */
//void run(void) {
//	/* Main */
//	static uint8_t nextkey=255; /* Start at an end */
//	static bool changed=true;
//	static uint64_t cycles=0;
//	/* Menu */
//	static int menu_selected=0, menu_page_max=0;
//	static bool menu_folder_changed=true;
//	size_t menu_next_name_len=0;
//	File menu_tmp_top, menu_tmp_next;
//	int menu_i=0;
//	char menu_c=0x00;
//	/* Bar */
//	static int bar_selected=0;
//
//	/* Book */
//	static bool changed_pages=true;
//
//	if (true==menu_folder_changed) {
//		menu_folder_changed=false;
//		menu_page_max=get_folder_count();
//	}
//
//	if (cycles%30==0) {
//		//Serial.printf("%d, %d, %d, %d, %d, %d, %d, %d\n", buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
//		//Serial.printf("time: %d, cycle: %d\n", millis(), cycles);
//	}
//	nextkey=bufpop();
//	switch(m.state) {
//		case BOOK:
//			if (LEFT_BTN==nextkey) {
//				while (true) Serial.printf("left\n");;
//			} else if (RIGHT_BTN==nextkey) {
//				while (true) Serial.printf("right\n");;
//			} else if (CONFIRM_BTN==nextkey) {
//				m.state=BAR;
//				changed=true;
//				break;
//			}
//
//			if (true==changed_pages || true==changed) {
//				Serial.printf("meow");
//				scr->clear(0x00);
//				scr->printf(0, 0, BLACK, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"nyanynanyanyanynanyanyanyanyannyan\n");
//
//				scr_refresh_count();
//				//scr->printf(0, 0, WHITE, FONT_SEL_F(pearlbasic, 8), 8, (const char *)"%s\n", m.pages[0]);
//
//				changed_pages=false;
//				changed=false;
//			}			
//
//			break;
//		case BAR:
//			if (true==changed) {
//				bar_display(bar_selected);
//				scr_refresh_count();
//				changed=false;
//			}
//
//			if (LEFT_BTN==nextkey) {
//				bar_selected--;
//				changed=true;
//			} else if (RIGHT_BTN==nextkey) {
//				bar_selected++;
//				changed=true;
//			} 
//
//			if (bar_selected>1) bar_selected=0;
//			if (bar_selected<0) bar_selected=1;
//
//			if (CONFIRM_BTN==nextkey) {
//				switch (bar_selected) {
//					case 0:
//						m.state=MENU;
//						scr->clear(0x00);
//						changed=true;
//						menu_folder_changed=true;
//						break;
//					case 1:
//						m.state=BOOK;
//						changed=true;
//						break;
//					default:
//						break;
//				
//				}
//			}
//
//			break;
//		case MENU:
//			if (LEFT_BTN==nextkey) {
//				menu_selected--;
//				changed=true;
//			} else if (RIGHT_BTN==nextkey) {
//				menu_selected++;
//				changed=true;
//			}
//			if (menu_selected>menu_page_max) menu_selected=0;
//			if (menu_selected<0) menu_selected=menu_page_max;
//
//			if (nextkey!=CONFIRM_BTN && changed==true) {
//				/* This should probably close all files beforehand? */
//				menu_display(menu_selected);
//				changed=false;
//			} else {
//				if (CONFIRM_BTN==nextkey) {
//					/* Close all files prior. THis might be bad...*/
//					if (menu_tmp_top) menu_tmp_top.close();
//					if (menu_tmp_next) menu_tmp_next.close();
//					menu_tmp_top=SD.open(m.working_path);
//					for (menu_i=-1;menu_i<menu_selected;menu_i++) {
//						if (menu_tmp_next) menu_tmp_next.close();
//						menu_tmp_next=menu_tmp_top.openNextFile();
//					}
//
//					if (menu_tmp_next) {
//						menu_next_name_len=strlen(menu_tmp_next.name());
//						if (menu_next_name_len+m.working_path_len>MAX_WORKING_PATH_LEN) {
//							Serial.printf("name is too long to add to path... create error here later");
//							while (1);;
//						} else {
//							if (menu_tmp_next.isDirectory()) {
//								strncpy((m.working_path+m.working_path_len), menu_tmp_next.name(), menu_next_name_len);
//								FAIL_DELAY(scr->clear(0x00), "SD INIT failed");
//								m.working_path_len=menu_next_name_len;
//								changed=true;
//								menu_folder_changed=true;
//								menu_selected=0;
//							} else {
//								m.nth_file_from_top=menu_i+1;
//								menu_tmp_top.rewindDirectory();
//								for (menu_i=-1;menu_i<menu_selected;menu_i++) {
//									if (m.opened_file) m.opened_file.close();
//									m.opened_file=menu_tmp_top.openNextFile();
//								}
//								m.state=BOOK;
//							}
//							menu_i=0;
//							if (menu_tmp_next) menu_tmp_next.close();
//							if (menu_tmp_top) menu_tmp_top.close();
//							break;
//						}
//					} else {
//						/* Go up 1 directory*/
//						while((menu_c=m.working_path[m.working_path_len]!='/') && m.working_path_len>0) m.working_path[m.working_path_len--]='\0';
//						m.working_path_len++;
//						FAIL_DELAY(scr->clear(0x00), "SD INIT failed");
//						menu_i=0;
//
//						changed=true;
//						menu_folder_changed=true;
//						menu_selected=0;
//
//						if (menu_tmp_next) menu_tmp_next.close();
//						if (menu_tmp_top) menu_tmp_top.close();
//					}
//				}
//			}
//			break;
//		default:
//			/* SOmething wacky happened....*/
//			m.state=MENU;
//			break;
//	}
//	delay(5);
//	cycles++;
//}

void loop(void) {

	//scr->clear(0x00);
	//FAIL_DELAY(scr->full_refresh(), "full refresh\n");
	//scr->printf(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"1234567890123456789");
	//FAIL_DELAY(scr->partial_refresh(), "ref");
	////FAIL_DELAY(scr->full_refresh(), "full refresh\n");
	//scr_refresh_count();

	char page[PAGE_SIZE];
	size_t d1, d2, d3;
	//d2=next(d1, false, 16);
	//d3=next(d2, false, 16);
	//Serial.printf("%d\n", d1);
	//Serial.printf("%d\n", d2);
	//Serial.printf("%d\n", d3);

	d1=next(0, false, 16);
	memset(page, 0, PAGE_SIZE);
	page[PAGE_SIZE-1]='\0';
	m.opened_file.seek(0);
	m.opened_file.readBytes(page, d1);
	page[d1]='\0';
	scr->printf_word(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s", page);
	scr_refresh_count();

	while (bufpop()!=LEFT_BTN) ;;

	d2=next(d1, false, 16);
	memset(page, 0, PAGE_SIZE);
	page[PAGE_SIZE-1]='\0';
	m.opened_file.seek(d1);
	m.opened_file.readBytes(page, d2);
	page[d2]='\0';
	scr->printf_word(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s", page);
	scr_refresh_count();

	while (bufpop()!=LEFT_BTN) ;;

	d3=next(d2, false, 16);
	memset(page, 0, PAGE_SIZE);
	page[PAGE_SIZE-1]='\0';
	m.opened_file.seek(d2);
	m.opened_file.readBytes(page, d3);
	page[d3]='\0';
	scr->printf_word(0, 0, BLACK, FONT_SEL_F(pearlbasic, 16), 16, (const char *)"%s", page);
	scr_refresh_count();





	/*break*/ 
	while (1);;
}
