#include "esp_camera.h"
#include <WiFi.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <WebSocketsServer.h>

//
// WARNING!!! PSRAM IC required for UXGA resolution and high JPEG quality
//            Ensure ESP32 Wrover Module or other board with PSRAM is selected
//            Partial images will be transmitted if image exceeds buffer size
//
//            You must select partition scheme from the board menu that has at least 3MB APP space.
//            Face Recognition is DISABLED for ESP32 and ESP32-S2, because it takes up from 15
//            seconds to process single frame. Face Detection is ENABLED if PSRAM is enabled as well

// ===================
// Select camera model
// ===================
//#define CAMERA_MODEL_WROVER_KIT // Has PSRAM
//#define CAMERA_MODEL_ESP_EYE  // Has PSRAM
#define CAMERA_MODEL_AI_THINKER // Has PSRAM
// ** Espressif Internal Boards **
//#define CAMERA_MODEL_ESP32_CAM_BOARD
//#define CAMERA_MODEL_ESP32S2_CAM_BOARD
//#define CAMERA_MODEL_ESP32S3_CAM_LCD
//#include "camera_pins.h"

//Module: ST7789_DRIVER(TFT)
//     MOSI SCLK CS DC RESET Width Height
//GPIO   2    4  15 14  -1    240   240

//set OV3660 pin definition
#define PWDN_GPIO_NUM  32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM  0
#define SIOD_GPIO_NUM  26
#define SIOC_GPIO_NUM  27

#define Y9_GPIO_NUM    35
#define Y8_GPIO_NUM    34
#define Y7_GPIO_NUM    39
#define Y6_GPIO_NUM    36
#define Y5_GPIO_NUM    21
#define Y4_GPIO_NUM    19
#define Y3_GPIO_NUM    18
#define Y2_GPIO_NUM    5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM  23
#define PCLK_GPIO_NUM  22

// 4 for flash led or 33 for normal led
#define LED_GPIO_NUM   4

#define LED_PIN 33
bool connectTimeoutFG = false;

int temporaryStatus = 0; 
unsigned long beginMillis = 0;
unsigned long currentMillis = 0;
const unsigned long IntervalMillis = 10000;

// ===========================
// Enter your WiFi credentials
// ===========================
const char *home_ssid = "4fostex";
const char *home_password = "12zxcvbnm";
const char *office_ssid = "WinPOS_Office";
const char *office_password = "0286657955";

// set WebSocket identity --------
const char* ssid = "tlddt";
const char* password = "16568439";
#define STREAM_TOKEN "mytoken"

void startCameraServer();
void setupLedFlash(int pin);

TFT_eSPI tft = TFT_eSPI();

// WebSocket -------------------------------------
WebSocketsServer webSocket = WebSocketsServer(81);
#define MAX_WS_CLIENTS 6
bool ws_auth[MAX_WS_CLIENTS];

volatile bool streamingEnabled = true;
uint32_t frameIntervalMs = 100; // 10 FPS -> 100 ms
uint32_t lastFrameMillis = 0;
int jpeg_quality = 12;
framesize_t framesize_setting = FRAMESIZE_QQVGA; // default

// WebSocket event -------------------------------
void handleWebSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch(type) {
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("WS[%u] connected from %s\n", num, ip.toString().c_str());
      ws_auth[num] = false; // 預設未驗證
    } break;
    case WStype_DISCONNECTED: {
      Serial.printf("WS[%u] disconnected\n", num);
      ws_auth[num] = false;
    } break;
    case WStype_TEXT: {
      String msg = String((char*)payload);
      Serial.printf("WS[%u] text: %s\n", num, msg.c_str());
      // 驗證: 客戶端必須先送 AUTH:token
      if (msg.startsWith("AUTH:")) {
        String t = msg.substring(5);
        if (t == STREAM_TOKEN) {
          ws_auth[num] = true;
          webSocket.sendTXT(num, "AUTH_OK");
          Serial.printf("WS[%u] AUTH OK\n", num);
        } else {
          webSocket.sendTXT(num, "AUTH_FAIL");
          Serial.printf("WS[%u] AUTH FAIL\n", num);
        }
        return;
      }
      // 控制指令: START / STOP / SET_QUALITY:xx / SET_RES:QVGA
      if (!ws_auth[num]) {
        webSocket.sendTXT(num, "DENIED");
        return;
      }
      if (msg == "START") {
        streamingEnabled = true;
        webSocket.sendTXT(num, "STREAMING_STARTED");
      } else if (msg == "STOP") {
        streamingEnabled = false;
        webSocket.sendTXT(num, "STREAMING_STOPPED");
      } else if (msg.startsWith("SET_QUALITY:")) {
        int q = msg.substring(12).toInt();
        if (q < 5) q = 5;
        if (q > 63) q = 63;
        jpeg_quality = q;
        sensor_t* s = esp_camera_sensor_get();
        if (s) s->set_quality(s, jpeg_quality);
        webSocket.sendTXT(num, "OK");
      } else if (msg.startsWith("SET_RES:")) {
        String r = msg.substring(8);
        sensor_t* s = esp_camera_sensor_get();
        if (s) {
          if (r == "QQVGA") s->set_framesize(s, FRAMESIZE_QQVGA);
          else if (r == "QQVGA2") s->set_framesize(s, FRAMESIZE_QQVGA);
          else if (r == "QQVGA3") s->set_framesize(s, FRAMESIZE_QQVGA);
          else if (r == "QQVGA4") s->set_framesize(s, FRAMESIZE_QQVGA);
          else if (r == "QQVGA5") s->set_framesize(s, FRAMESIZE_QQVGA);
          else if (r == "QVGA") s->set_framesize(s, FRAMESIZE_QVGA);
          else if (r == "CIF") s->set_framesize(s, FRAMESIZE_CIF);
          else if (r == "VGA") s->set_framesize(s, FRAMESIZE_VGA);
          else if (r == "SVGA") s->set_framesize(s, FRAMESIZE_SVGA);
          else if (r == "XGA") s->set_framesize(s, FRAMESIZE_XGA);
          else if (r == "UXGA") s->set_framesize(s, FRAMESIZE_UXGA);
        }
        webSocket.sendTXT(num, "OK");
      } else {
        webSocket.sendTXT(num, "UNKNOWN_CMD");
      }
    } break;
    case WStype_BIN:
      // 可處理二進位指令（不使用）
      break;
    default:
      break;
  }
}

// --------------------------- Simple HTTP page for testing ---------------------------
const char* index_html = R"rawliteral(
<!doctype html>
<html>
<head>
  <meta charset="utf-8">
  <title>ESP32-CAM WebSocket Stream</title>
</head>
<body>
  <h3>ESP32-CAM WebSocket Stream</h3>
  <p>請先按 <b>Connect</b> 並送出 AUTH: token (預設 token: mysecret)</p>
  <input id="token" placeholder="stream token" value="mysecret"/>
  <button onclick="connect()">Connect</button>
  <button onclick="start()">Start</button>
  <button onclick="stop()">Stop</button>
  <br><br>
  <img id="v" style="max-width:100%;border:1px solid #444;" />
<script>
var ws;
function connect(){
  var host = location.hostname;
  // 使用 ws://host:81
  ws = new WebSocket("ws://"+host+":81/");
  ws.binaryType = "arraybuffer";
  ws.onopen = function(){
    console.log("open");
    var t = document.getElementById('token').value;
    ws.send("AUTH:"+t);
  };
  ws.onmessage = function(evt){
    // 文字訊息
    if (typeof evt.data === 'string'){
      console.log("msg", evt.data);
      return;
    }
    // binary = jpeg image
    var blob = new Blob([evt.data], {type: 'image/jpeg'});
    var url = URL.createObjectURL(blob);
    var img = document.getElementById('v');
    img.src = url;
    // 釋放 objectURL
    setTimeout(()=> URL.revokeObjectURL(url), 1000);
  };
  ws.onclose = function(){ console.log("closed");};
  ws.onerror = function(e){ console.log("error", e);};
}
function start(){ if(ws) ws.send("START"); }
function stop(){ if(ws) ws.send("STOP"); }
</script>
</body>
</html>
)rawliteral";

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  Serial.println();

  // Turn off the camera flash
  pinMode(LED_PIN,OUTPUT);
  digitalWrite(LED_PIN,LOW);

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  //config.frame_size = FRAMESIZE_UXGA;
  config.frame_size = FRAMESIZE_240X240;
  //config.pixel_format = PIXFORMAT_JPEG;  // for streaming
  config.pixel_format = PIXFORMAT_RGB565; // for face detection/recognition or send to tft (needn't decode if no use jpeg)
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.jpeg_quality = 12;
  config.fb_count = 1;  //if module is ESP32S3 ,config.fb_count

  // if PSRAM IC present, init with UXGA resolution and higher JPEG quality for larger pre-allocated frame buffer.
  if (config.pixel_format == PIXFORMAT_JPEG) {
    if (psramFound()) {
      config.jpeg_quality = 10;
      config.fb_count = 2;
      config.grab_mode = CAMERA_GRAB_LATEST;
    } else {
      // Limit the frame size when PSRAM is not available
      config.frame_size = FRAMESIZE_SVGA;
      config.fb_location = CAMERA_FB_IN_DRAM;
    }
  } else {
    config.frame_size = FRAMESIZE_240X240;  // Best option for face detection/recognition
  }

  // camera init
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x", err);
    return;
  }

  sensor_t *s = esp_camera_sensor_get();
  // initial sensors are flipped vertically and colors are a bit saturated
  if (s->id.PID == OV3660_PID) {
    s->set_vflip(s, 1);        // flip it back
    s->set_brightness(s, 1);   // up the brightness just a bit
    s->set_saturation(s, -2);  // lower the saturation
  }
  // drop down frame size for higher initial frame rate
  if (config.pixel_format == PIXFORMAT_JPEG) {
    s->set_framesize(s, FRAMESIZE_QVGA);
  }

  // Setup LED FLash if LED pin is defined in camera_pins.h
  #if defined(LED_GPIO_NUM)
    setupLedFlash(LED_GPIO_NUM);
  #endif

  //TFT initialize && TFT test
  tft.init();
  tft.setRotation(1); //0: No rotation; 1: Rotate 90 degrees clockwise; 2: Rotate 180 degrees; 3: Rotate 270 degrees clockwise  
  tft.fillScreen(TFT_RED);
  delay(500);
  tft.fillScreen(TFT_GREEN);
  delay(500);
  tft.fillScreen(TFT_BLUE);
  delay(500);  
  tft.fillScreen(TFT_BLACK);  

  tft.drawRect(0,0,TFT_WIDTH-2,TFT_HEIGHT-2,TFT_GREEN);
  tft.setCursor(0,4,4);
  tft.setTextColor(TFT_WHITE);
  //tft.println("TFT Test.");

  beginMillis = millis();
  WiFi.begin(home_ssid, home_password);
  WiFi.setSleep(false);

  Serial.printf("%s to connecting",home_ssid);
  tft.printf("%s to connecting",home_ssid);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    tft.print(".");
    temporaryStatus = WiFi.status();
    if((millis()-beginMillis)> IntervalMillis){
      temporaryStatus = WiFi.status();
      WiFi.disconnect();
      connectTimeoutFG = true;
      break;
    }
  }

  if(temporaryStatus != WL_CONNECTED || connectTimeoutFG){
    beginMillis = millis();    
    WiFi.begin(office_ssid, office_password);
    WiFi.setSleep(false);  

    tft.fillRect(1,1,TFT_WIDTH-2,TFT_HEIGHT-2,TFT_BLACK);
    tft.setCursor(0,4,4);
    Serial.printf("%s to connecting", office_ssid);
    tft.printf("%s to connecting", office_ssid);

    while (WiFi.status() != WL_CONNECTED) {
      delay(500);
      Serial.print(".");
      tft.print(".");
      temporaryStatus = WiFi.status();
      if((millis()-beginMillis)> IntervalMillis){
        temporaryStatus = WiFi.status();
        WiFi.disconnect();
        connectTimeoutFG = true;
        break;;
      }
    }      
  }

  tft.fillRect(1,1,TFT_WIDTH-1,TFT_HEIGHT-1,TFT_BLACK); //清除螢幕&游標定位
  tft.setCursor(0,4,4);

  if(temporaryStatus == WL_CONNECTED){
    IPAddress ip = WiFi.localIP();
    tft.printf("connected to http://%d.%d.%d.%d\n", ip[0],ip[1],ip[2],ip[3]); //螢幕顯示 Wifi 取得之IP
    //tft.printf("connected to %s", WiFi.localIP().toString().c_str());
    tft.printf("signal strength : %ld\n",WiFi.RSSI()); //螢幕顯示 Wifi 強度
    Serial.printf("\nWiFi connected");    
  }else{
    IPAddress ip = WiFi.localIP();
    tft.printf("connect failed");
    Serial.printf("\nWiFi connect fail");  
  }

  delay(5000);

  //startCameraServer();

  Serial.print("Camera Ready! Use 'http://");
  Serial.print(WiFi.localIP());
  Serial.println("' to connect");

  WiFiServer httpServer(80);
  httpServer.begin();

  webSocket.begin();
  webSocket.onEvent(handleWebSocketEvent);
  Serial.println("WebSocket server started on port 81");

  WiFiServer * pServer = new WiFiServer(80);
  pServer->begin();
  delete pServer;
}

WiFiServer globalHttp(80);

void loop() {

  webSocket.loop();

  // serve index page simple
  WiFiClient client = globalHttp.available();
  if (client) {
    // Read first line
    String req = client.readStringUntil('\r');
    client.read(); client.read(); // consume \n
    // Send index page for any GET
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.print("Content-Length: ");
    client.println(strlen(index_html));
    client.println("Connection: close");
    client.println();
    client.print(index_html);
    delay(1);
    client.stop();
  }

  // streaming loop (throttled)
  if (streamingEnabled && (millis() - lastFrameMillis >= frameIntervalMs)) {
    lastFrameMillis = millis();
    // grab frame
    camera_fb_t * fb = esp_camera_fb_get();
    while (!fb) {
      Serial.println("Frame capture failed");
      continue;
    }
    // broadcast binary jpeg to all authenticated clients
    for (uint8_t i = 0; i < MAX_WS_CLIENTS; i++) {
      if (ws_auth[i]) {
        // send binary JPEG
        webSocket.sendBIN(i, fb->buf, fb->len);
      }
    }
    esp_camera_fb_return(fb);
  }

  delay(1); // yield

  /***
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) return;

  uint16_t *src = (uint16_t *)fb->buf;
  static uint16_t linebuf[240];

  tft.startWrite();

  for (int y = 0; y < 240; y++) {
    memcpy(linebuf, src + y*fb->width, 240*2);

    tft.pushImage(0,y,240,1,linebuf);
    //tft.pushImage(0, y, 240, 1, src + y * fb->width);
  }

  tft.endWrite();

  esp_camera_fb_return(fb);
  // Do nothing. Everything is done in another task by the web server
  //delay(10000);
  ***/
}
