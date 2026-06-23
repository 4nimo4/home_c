#include <Arduino_LED_Matrix.h>

// ================== ГЛОБАЛЬНЫЕ ОБЪЕКТЫ И НАСТРОЙКИ ==================

// Матрица светодиодов на Arduino UNO R4 WiFi
ArduinoLEDMatrix matrix;

// Координаты точек на матрице (0..11 по X, 0..7 по Y)
// "RX" и "TX" – две точки слева, которые мигают при приёме/передаче
const uint8_t RX_COL   = 0;   // столбец индикатора RX
const uint8_t RX_ROW   = 0;   // строка индикатора RX

const uint8_t TX_COL   = 0;   // столбец индикатора TX
const uint8_t TX_ROW   = 2;   // строка индикатора TX

// WORK – «рабочий» светодиод на матрице (показывает состояние)
const uint8_t WORK_COL = 4;   // столбец пикселя WORK
const uint8_t WORK_ROW = 3;   // строка пикселя WORK

// Кнопка на D2, используем INPUT_PULLUP: нажатие = LOW
const int PIN_BTN = 2;

// Состояние кнопки в предыдущем цикле (для детекции фронта нажатия)
bool last_btn_state = HIGH;

// Текущее (по нашему мнению) состояние синего LED STM32.
// Мы его не считываем по ноге, поэтому просто храним локально.
bool work_stm32_state = false; 

// ------- Вспышки RX/TX на матрице -------
// При каждом принятом/переданном байте зажигаем соответствующий пиксель
// на короткое время FLASH_TIME_MS мс.
bool     rx_flash_active   = false;   // сейчас RX‑пиксель горит?
uint32_t rx_flash_deadline = 0;       // момент времени, когда нужно погасить RX
bool     tx_flash_active   = false;   // сейчас TX‑пиксель горит?
uint32_t tx_flash_deadline = 0;       // момент времени, когда нужно погасить TX
const uint32_t FLASH_TIME_MS = 80;    // длительность вспышки, мс

// Состояние «рабочего» светодиода (пиксель WORK на матрице)
bool work_led_on = false;

// Буфер 8×12 для матрицы: 8 строк (Y), 12 столбцов (X)
// frame[row][col] = 0/1
uint8_t frame[8][12];  // [row][col]

// ====================== РАБОТА С МАТРИЦЕЙ ==========================

// Установить / сбросить один пиксель в локальном буфере.
// Физически на матрицу не отправляем — это делает updateMatrix().
void setPixel(uint8_t col, uint8_t row, bool on)
{
  // Проверка выхода за границы матрицы 12×8
  if (col > 11 || row > 7) return;
  frame[row][col] = on ? 1 : 0;
}

// Обновить физическую матрицу из буфера frame.
void updateMatrix()
{
  matrix.renderBitmap(frame, 8, 12);
}

// Включить или выключить «рабочий» пиксель WORK.
void turnWorkLed(bool on)
{
  work_led_on = on;                      // запоминаем состояние
  setPixel(WORK_COL, WORK_ROW, on);      // меняем пиксель в буфере
  updateMatrix();                        // отрисовываем
}

// Короткая вспышка RX‑пикселя при приёме байта по Serial1.
void flashRx()
{
  setPixel(RX_COL, RX_ROW, true);                // зажигаем RX
  rx_flash_active   = true;                      // вспышка активна
  rx_flash_deadline = millis() + FLASH_TIME_MS;  // время выключения
  updateMatrix();                                // обновляем матрицу
}

// Короткая вспышка TX‑пикселя при передаче байта по Serial1.
void flashTx()
{
  setPixel(TX_COL, TX_ROW, true);                // зажигаем TX
  tx_flash_active   = true;                      // вспышка активна
  tx_flash_deadline = millis() + FLASH_TIME_MS;  // время выключения
  updateMatrix();                                // обновляем матрицу
}

// ================== SETUP / LOOP ==================

void setup() {
  // Кнопка на D2: включаем внутреннюю подтяжку к питанию
  pinMode(PIN_BTN, INPUT_PULLUP);

  // Serial (USB) к ПК — для логов и ввода команд
  Serial.begin(115200);
  // Serial1 — аппаратный UART к STM32 (TX1/RX1 на UNO R4 WiFi)
  Serial1.begin(115200);

  // Инициализация LED‑матрицы
  matrix.begin();

  // Полная очистка буфера матрицы (все пиксели = 0)
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 12; c++)
      frame[r][c] = 0;
  updateMatrix();

  Serial.println("Arduino UNO R4 WiFi ready (matrix LEDs)");
}

void loop() {
  handleSerial1Rx();   // приём от STM32, вспышка RX, реакция на команды
  handleFlashLeds();   // гашение вспышек RX/TX по таймеру
  handleButton();      // обработка кнопки и отправка 'A'/'a' на STM32
  handleUsbSerial();   // пересылка команд с ПК через USB на STM32
}

// === Приём от STM32 по Serial1 (без CRC) ===
// Читаем байты как символы и реагируем на 'A','a','B','b','S'.

void handleSerial1Rx() {
  while (Serial1.available()) {
    char ch = Serial1.read();

    // Вспышка RX‑пикселя на матрице при каждом принятом байте
    flashRx();

    switch (ch) {
      case 'A':
        // STM32 сообщает: Led WORK_STM32 = ON
        work_stm32_state = true;
        Serial.println("STM32->ARD: 'A': Led WORK_STM32 = ON");
        break;

      case 'a':
        // STM32 сообщает: Led WORK_STM32 = OFF
        work_stm32_state = false;
        Serial.println("STM32->ARD: 'a': Led WORK_STM32 = OFF");
        break;

      case 'B':
        // STM32 включает WORK на Arduino (пиксель на матрице)
        turnWorkLed(true);
        Serial.println("STM32->ARD: 'B': Led WORK_ARD = ON");
        break;

      case 'b':
        // STM32 выключает WORK на Arduino
        turnWorkLed(false);
        Serial.println("STM32->ARD: 'b': Led WORK_ARD = OFF");
        break;

      case 'S':
        // Примитивный пример: пока только логируем запрос статуса
        Serial.println("STM32->ARD: 'S': status request (not handled yet)");
        break;

      default:
        // Неизвестный/сырой байт — просто выводим его и код в HEX
        Serial.print("STM32->ARD RAW: '");
        Serial.print(ch);
        Serial.print("' (0x");
        Serial.print((uint8_t)ch, HEX);
        Serial.println(")");
        break;
    }
  }
}

// === Гашение вспышек RX/TX ===
// Периодически проверяем таймеры вспышек и, если время вышло,
// гасим соответствующий пиксель.

void handleFlashLeds() {
  uint32_t now = millis();

  // RX‑вспышка
  if (rx_flash_active && (int32_t)(now - rx_flash_deadline) >= 0) {
    rx_flash_active = false;            // вспышка закончилась
    setPixel(RX_COL, RX_ROW, false);    // гасим пиксель RX
    updateMatrix();                     // обновляем матрицу
  }

  // TX‑вспышка
  if (tx_flash_active && (int32_t)(now - tx_flash_deadline) >= 0) {
    tx_flash_active = false;            // вспышка закончилась
    setPixel(TX_COL, TX_ROW, false);    // гасим пиксель TX
    updateMatrix();                     // обновляем матрицу
  }
}

// === Кнопка: отправка 'A'/'a' ===
// На каждое нажатие кнопки (фронт HIGH->LOW) по очереди отправляем
// 'A' (включить LED STM32) или 'a' (выключить).
// Локальная переменная work_stm32_state считает, что сейчас на STM32.

void handleButton() {
  bool btn = digitalRead(PIN_BTN);  // текущее состояние кнопки

  // Обнаружение нажатия: раньше было HIGH, сейчас LOW
  if (last_btn_state == HIGH && btn == LOW) {
    char ch;

    if (!work_stm32_state) {
      // По нашему мнению, STM32 LED сейчас ВЫКЛ → отправляем 'A' (включить)
      ch = 'A';
      work_stm32_state = true;
    } else {
      // По нашему мнению, STM32 LED сейчас ВКЛ → отправляем 'a' (выключить)
      ch = 'a';
      work_stm32_state = false;
    }

    // Отправляем байт напрямую в UART1 (без CRC/кадра)
    Serial1.write(ch);
    Serial.print("ARD Button -> STM32: '");
    Serial.print(ch);
    Serial.println("'");

    // Вспышка TX на матрице
    flashTx();
  }

  // Запоминаем состояние для следующей итерации
  last_btn_state = btn;
}

// === USB → STM32 ===
// Всё, что пользователь вводит в Serial Monitor по USB (кроме \r/\n),
// отправляем на STM32 «как есть» одним байтом. Индикация через TX‑пиксель.

void handleUsbSerial() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r' || ch == '\n') continue; // игнорируем переводы строки

    Serial1.write(ch);                      // пересылаем байт в STM32
    Serial.print("USB -> STM32: '");
    Serial.print(ch);
    Serial.println("'");

    // Вспышка TX на матрице
    flashTx();
  }
}