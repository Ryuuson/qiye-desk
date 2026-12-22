/*Using LVGL with Arduino requires some extra steps:
 *Be sure to read the docs here: https://docs.lvgl.io/master/get-started/platforms/arduino.html  */

#include <lvgl.h>
#include "ExperimentUI.h"
#include "PetTransfer.h"

/*To use the built-in examples and demos of LVGL uncomment the includes below respectively.
 *You also need to copy `lvgl/examples` to `lvgl/src/examples`. Similarly for the demos `lvgl/demos` to `lvgl/src/demos`.
 *Note that the `lv_examples` library is for LVGL v7 and you shouldn't install it for this version (since LVGL v8)
 *as the examples and demos are now part of the main LVGL library. */

// #include <examples/lv_examples.h>
// #include <demos/lv_demos.h>

// LVGL draws a landscape frame. The panel still receives its native 320 x 480.
constexpr int ScreenWidth = 480, ScreenHeight = 320;
constexpr int LandscapeRotation = 1; // 3 for the opposite mounting direction


#include <Arduino_GFX_Library.h>

#include "TCA9554.h"

#include "esp_lcd_touch_axs15231b.h"
#include <Wire.h>

#define GFX_BL 6  // default backlight pin, you may replace DF_GFX_BL to actual backlight pin

#define LCD_QSPI_CS   12
#define LCD_QSPI_CLK  5
#define LCD_QSPI_D0   1
#define LCD_QSPI_D1   2
#define LCD_QSPI_D2   3
#define LCD_QSPI_D3   4

#define I2C_SDA       8
#define I2C_SCL       7

TCA9554 TCA(0x20);

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_QSPI_CS, LCD_QSPI_CLK, LCD_QSPI_D0, LCD_QSPI_D1, LCD_QSPI_D2, LCD_QSPI_D3);

Arduino_GFX *gfx = new Arduino_AXS15231B(bus, -1 /* RST */, 0 /* rotation */, false, 320, 480);



lv_display_t *disp;
uint16_t *panelFrame;

#if LV_USE_LOG != 0
void my_print(lv_log_level_t level, const char *buf)
{
  LV_UNUSED(level);
  Serial.println(buf);
  Serial.flush();
}
#endif

uint32_t millis_cb(void)
{
  return millis();
}

/* LVGL calls it when a rendered image needs to copied to the display*/
void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
  // The inverse of BSP rotation 1 is (x, y) -> (319-y, x).
  lv_draw_sw_rotate(px_map, panelFrame, ScreenWidth, ScreenHeight,
                    ScreenWidth * 2, ScreenHeight * 2,
                    LandscapeRotation == 1 ? LV_DISPLAY_ROTATION_270 : LV_DISPLAY_ROTATION_90,
                    LV_COLOR_FORMAT_RGB565);
  gfx->draw16bitRGBBitmap(0, 0, panelFrame, ScreenHeight, ScreenWidth);

  /*Call it to tell LVGL you are ready*/
  lv_disp_flush_ready(disp);
}

/*Read the touchpad*/
void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data)
{
  touch_data_t touch_data;
  bsp_touch_read();

  if (bsp_touch_get_coordinates(&touch_data)) {
    data->state = LV_INDEV_STATE_PR;
    /*Set the coordinates*/
    data->point.x = touch_data.coords[0].x;
    data->point.y = touch_data.coords[0].y;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

void setup()
{
#ifdef DEV_DEVICE_INIT
  DEV_DEVICE_INIT();
#endif
  Wire.begin(I2C_SDA, I2C_SCL);
  if (!desk_motion::checkpoint("start")) {
    desk_motion::restartWire();
    desk_motion::checkpoint("restart");
  }
  TCA.begin();
  TCA.pinMode1(1, OUTPUT);
  TCA.write1(1, 1);
  delay(10);
  TCA.write1(1, 0);
  delay(10);
  TCA.write1(1, 1);
  delay(200);
  bsp_touch_init(&Wire, -1, LandscapeRotation, ScreenWidth, ScreenHeight);
  desk_motion::checkpoint("after_tca");
  Serial.setRxBufferSize(4096);
  Serial.setRxBufferSize(16384);
  Serial.setTxBufferSize(2048);
  Serial.begin(115200);
  // Serial.setDebugOutput(true);
  // while(!Serial);
  Serial.println("Arduino_GFX LVGL_Arduino_v9 example ");
  String LVGL_Arduino = String('V') + lv_version_major() + "." + lv_version_minor() + "." + lv_version_patch();
  Serial.println(LVGL_Arduino);

  // Init Display
  if (!gfx->begin())
  {
    Serial.println("gfx->begin() failed!");
  }
  gfx->fillScreen(RGB565_BLACK);

#ifdef GFX_BL
  pinMode(GFX_BL, OUTPUT);
  digitalWrite(GFX_BL, HIGH);
#endif

  lv_init();

  /*Set a tick source so that LVGL will know how much time elapsed. */
  lv_tick_set_cb(millis_cb);

  /* register print function for debugging */
#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif

  constexpr size_t frameBytes = ScreenWidth * ScreenHeight * sizeof(uint16_t);
  auto drawFrame = heap_caps_malloc(frameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  panelFrame = (uint16_t *)heap_caps_malloc(frameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!drawFrame || !panelFrame)
  {
    Serial.println("LVGL disp_draw_buf allocate failed!");
  }
  else
  {
    disp = lv_display_create(ScreenWidth, ScreenHeight);
    lv_display_set_flush_cb(disp, my_disp_flush);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, drawFrame, nullptr, frameBytes, LV_DISPLAY_RENDER_MODE_FULL);

    /*Initialize the (dummy) input device driver*/
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER); /*Touchpad should have POINTER type*/
    lv_indev_set_read_cb(indev, my_touchpad_read);

    // Create the Qiye home after display and touch registration.
    desk_home::begin(__DATE__ " " __TIME__, ScreenWidth, ScreenHeight);
  }

  Serial.println("Setup done");
}

void loop()
{
  for (int i = 0; i < 2048 && Serial.available(); ++i)
    if (workbench::feed(Serial.read(), millis(), pet_transfer::command, desk_home::usbTasks, voice_audio::asrResponse) && !voice_audio::testSpeaker())
      Serial.println("[TEST] audio busy or unavailable");
  if (pet_transfer::font_transfer::takeChanged()) desk_home::refreshFontUi();
  desk_home::poll();
  lv_task_handler(); /* let the GUI do its work */
  delay(5);
}
