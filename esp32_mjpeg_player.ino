/*
  ESP32-S3-Touch-LCD-5B MJPEG video player

  This sketch plays an MJPEG video file from an SD card on the Waveshare
  ESP32-S3-Touch-LCD-5B.

  Instructions:
  1. Format an SD card to FAT32.
  2. Create a video file named "video.mjpeg" and place it in the root of the SD card.
     You can use a tool like ffmpeg to convert a video to MJPEG format.
     Example ffmpeg command:
     ffmpeg -i input.mp4 -vf "fps=15,scale=800:480" -q:v 2 video.mjpeg
  3. Insert the SD card into the board.
  4. Upload this sketch to your ESP32-S3-Touch-LCD-5B.

  Required Libraries:
  - GFX Library for Arduino: https://github.com/moononournation/Arduino_GFX
  - ESP32_IO_Expander: Will be installed with the ESP32_Display_Panel library.
  - ESP32_Display_Panel: https://github.com/esp-arduino-libs/ESP32_Display_Panel
  - TJpg_Decoder: https://github.com/Bodmer/TJpg_Decoder
*/

#include <Arduino_GFX_Library.h>
#include <ESP32_Display_Panel.h>
#include <ESP32_IO_Expander.h>
#include <SPI.h>
#include <SD.h>
#include <TJpg_Decoder.h>

// -- Pin definitions --
// Taken from the Waveshare Wiki for ESP32-S3-Touch-LCD-5
// https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-5

#define PIN_LCD_BL          -1 // Backlight is controlled by the I/O expander
#define PIN_LCD_DE          5
#define PIN_LCD_VSYNC       3
#define PIN_LCD_HSYNC       46
#define PIN_LCD_PCLK        7
#define PIN_LCD_R0          1
#define PIN_LCD_R1          2
#define PIN_LCD_R2          39
#define PIN_LCD_R3          0
#define PIN_LCD_R4          40
#define PIN_LCD_G0          41
#define PIN_LCD_G1          42
#define PIN_LCD_G2          45
#define PIN_LCD_G3          48
#define PIN_LCD_G4          47
#define PIN_LCD_B0          21
#define PIN_LCD_B1          14
#define PIN_LCD_B2          17
#define PIN_LCD_B3          18
#define PIN_LCD_B4          38

// The CH422G I/O expander controls the SD card CS pin
// It is on EXIO4, which corresponds to pin 4 on the expander
#define SD_CS_EXPANDER_PIN  4

// SD Card SPI pins
#define SD_SCLK             12
#define SD_MOSI             11
#define SD_MISO             13

// -- Display settings --
#define SCREEN_WIDTH        800
#define SCREEN_HEIGHT       480

// -- Global objects --
Arduino_ESP32RGBPanel *rgb_panel = new Arduino_ESP32RGBPanel(
    PIN_LCD_DE, PIN_LCD_VSYNC, PIN_LCD_HSYNC, PIN_LCD_PCLK,
    PIN_LCD_R0, PIN_LCD_R1, PIN_LCD_R2, PIN_LCD_R3, PIN_LCD_R4,
    PIN_LCD_G0, PIN_LCD_G1, PIN_LCD_G2, PIN_LCD_G3, PIN_LCD_G4,
    PIN_LCD_B0, PIN_LCD_B1, PIN_LCD_B2, PIN_LCD_B3, PIN_LCD_B4,
    1 /* hsync_polarity */, 210 /* hsync_front_porch */, 30 /* hsync_pulse_width */, 16 /* hsync_back_porch */,
    1 /* vsync_polarity */, 22 /* vsync_front_porch */, 13 /* vsync_pulse_width */, 10 /* vsync_back_porch */
);

Arduino_GFX *gfx = new Arduino_ST7701S(rgb_panel, GFX_NOT_DEFINED /* RST */, 0 /* rotation */, true /* IPS */, SCREEN_WIDTH, SCREEN_HEIGHT);
ESP_IOExpander *expander = nullptr;
File videoFile;

// This function is called by the TJpg_Decoder library to draw the decoded pixel data
bool tft_output(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  if (y >= gfx->height()) return false;
  gfx->draw16bitRGBBitmap(x, y, bitmap, w, h);
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.println("MJPEG video player starting...");

  // Initialize the I/O expander
  expander = new ESP_IOExpander_CH422G(Wire, 0x20);
  expander->begin();
  expander->pinMode(SD_CS_EXPANDER_PIN, OUTPUT);
  expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH); // Deselect SD card initially

  // Initialize the display
  gfx->begin();
  gfx->fillScreen(BLACK);

  // Initialize the SD card
  Serial.println("Initializing SD card...");
  SPI.begin(SD_SCLK, SD_MISO, SD_MOSI);

  // Manually control the CS pin for SD card initialization
  expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
  if (!SD.begin()) {
      expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
      Serial.println("Card Mount Failed");
      gfx->setCursor(10, 10);
      gfx->setTextColor(RED);
      gfx->println("SD Card Mount Failed!");
      while (1);
  }
  expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
  uint8_t cardType = SD.cardType();
  if(cardType == CARD_NONE){
      Serial.println("No SD card attached");
      gfx->setCursor(10, 10);
      gfx->setTextColor(RED);
      gfx->println("No SD card attached!");
      return;
  }
  Serial.println("SD card initialized.");

  // Open the video file
  expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
  videoFile = SD.open("/video.mjpeg");
  expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
  if (!videoFile) {
    Serial.println("Failed to open video.mjpeg");
    gfx->setCursor(10, 10);
    gfx->setTextColor(RED);
    gfx->println("Failed to open video.mjpeg!");
    return;
  }

  // Initialize the JPEG decoder
  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(true);
  TJpgDec.setCallback(tft_output);
}

// TJpg_Decoder requires a function to read data from the stream
uint16_t read_from_stream(uint8_t* buff, uint16_t ndata) {
  expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
  uint16_t result = videoFile.read(buff, ndata);
  expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
  return result;
}


void loop() {
  expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
  bool file_available = videoFile.available();
  expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);

  if (!videoFile || !file_available) {
    // Rewind the file to loop the video
    expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
    videoFile.seek(0);
    expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
  }

  unsigned long start_time = millis();
  JRESULT res = TJpgDec.drawJpg(0, 0, read_from_stream);
  unsigned long duration = millis() - start_time;

  if (res == JDR_OK) {
    Serial.printf("Frame decoded in %lu ms\n", duration);
  } else {
    Serial.printf("JPEG decode failed, error: %d\n", res);
    // If decoding fails, it might be the end of the file or a corrupted frame.
    // Let's try to rewind.
    expander->digitalWrite(SD_CS_EXPANDER_PIN, LOW);
    videoFile.seek(0);
    expander->digitalWrite(SD_CS_EXPANDER_PIN, HIGH);
  }
}
