# ESP32S3 based epaper display, using my own UC8253 Display driver.

Items used:
  - ($3.65Aud for a pack of 5) Generic 3.3V micro SD card reader (Although tested with a generic 5V reader too), both purchased from Ali Express
  - ($~15Aud)UC8253 Board, Weact Studios 3.7" Black/White display. My driver only implements the B/W mode of UC8253, so even if you had a colour board, you'd need to modify it. I will perhaps add support in the future.
  - ($~10Aud)Knockoff ESP32 Wroom Devkit S3 N16R8 from Ali express.
  - BMS circuit (including battery around $20Aud total, TP4056 with BW01 charging board, TPS63802 Buck-Boost Converter, 2000 mAh Battery).
  - Total around $50 aud. Probably not worth it.

# Use:

Simply clone the archive to your PlatformIO projects folder, for me it is ```~/Documents``` (on linux)
```
cd ~/Documents/PlatformIO/Projects/
git clone https://github.com/Pearlthecatgirl/Ebook-Reader
cd Ebook-Reader
pio run -t clean && pio run -t upload
```
