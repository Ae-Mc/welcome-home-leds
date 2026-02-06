#include <Adafruit_NeoPixel.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#define PIN GPIO_NUM_21
#define NUMPIXELS 100
#define SSID ""
#define PASSWORD ""
#define ENDPOINT ""

bool is_show_leds = false;
Adafruit_NeoPixel strip =
    Adafruit_NeoPixel(NUMPIXELS, PIN, NEO_GRB + NEO_KHZ800);

// Структура для распределенного управления состоянием каждого пикселя [1]
struct PixelState {
    bool enabled;  // Флаг маски: true — активен, false — всегда выключен [2]
    uint8_t
        phaseOff;  // Индивидуальное смещение фазы для эффекта "вразнобой" [3]
    uint16_t
        hueOff;  // Индивидуальное смещение оттенка для радужного мерцания [3]
};

// Создаем массив структур для всей ленты [1]
PixelState leds[NUMPIXELS];

void show_leds_task(void* parameter);
bool show_leds(WiFiClientSecure& client);

void setup() {
    randomSeed(0);

    strip.begin();
    strip.show();  // Передача начальных данных (все выключено) [4]

    // Инициализация параметров для каждого пикселя
    for (int i = 13; i < NUMPIXELS; i++) {
        // Пример маскирования: выключаем каждый 10-й светодиод [2]
        // leds[i].enabled = (i % 10 != 0);
        leds[i].enabled = true;

        // Назначаем случайные смещения для асинхронности [3]
        leds[i].phaseOff = random(0, 128);
        leds[i].hueOff = random(0, 65536);
    }

    Serial.begin(9600);
    Serial.printf("Current core id: %d\n", xPortGetCoreID());
    Serial.flush();
    delay(1000);
    Serial.end();

    xTaskCreatePinnedToCore(show_leds_task,    // Функция задачи
                            "Show LEDs Task",  // Имя задачи
                            65535,             // Размер стека задачи
                            NULL,              // Параметр задачи
                            1,                 // Приоритет задачи
                            NULL,              // Указатель на задачу
                            0                  // Ядро для выполнения задачи
    );
}

void show_leds_task(void* parameter) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(SSID, PASSWORD);
    Serial.begin(9600);
    Serial.print("Connecting to WiFi ..");
    while (WiFi.status() != WL_CONNECTED) {
        Serial.print('.');
        delay(1000);
    }

    Serial.printf("\nConnected to WiFi! IP address: %s. Current core id: %d\n",
                  WiFi.localIP().toString().c_str(), xPortGetCoreID());

    WiFiClientSecure client;
    client.setInsecure();
    Serial.println("Client created.");
    while (true) {
        is_show_leds = show_leds(client);
        Serial.println("LEDs state: " + String(is_show_leds ? "ON" : "OFF"));
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

bool show_leds(WiFiClientSecure& client) {
    HTTPClient https;
    if (https.begin(client, ENDPOINT)) {
        int httpCode = https.GET();
        https.end();
        return (httpCode == 200);
    }
    return false;
}

void loop() {
    uint32_t time = millis();  // Использование неблокирующего времени [3]

    // Коэффициенты скорости анимации
    uint8_t breathSpeed = time / 64;
    uint16_t rainbowSpeed = time * 4;
    HTTPClient https;

    if (is_show_leds) {
        for (int i = 0; i < NUMPIXELS; i++) {
            // Проверка флага активности в структуре пикселя [2]
            if (leds[i].enabled) {
                // 1. Расчет яркости через 8-битную синусоиду с фазовым
                // сдвигом [3, 5]
                uint8_t rawBright =
                    strip.sine8(breathSpeed + leds[i].phaseOff) / 2 + 128;

                // Применяем гамма-коррекцию для визуальной плавности [6, 7]
                uint8_t brightness = strip.gamma8(rawBright);
                // 2. Расчет цвета в пространстве HSV для сохранения чистоты
                // оттенка [8, 9]
                uint16_t currentHue = rainbowSpeed + leds[i].hueOff;

                // Преобразуем HSV в 32-битный цвет с учетом яркости (Value)
                // [8]
                uint32_t color = strip.ColorHSV(currentHue, 255, brightness);

                strip.setPixelColor(i, color);
            } else {
                // Если пиксель выключен по маске [2]
                strip.setPixelColor(i, 0);
            }
        }
    } else {
        strip.clear();
    }

    strip.show();  // Отправка сформированного кадра в ленту [4]
}
