#include <Arduino_LED_Matrix.h>
#include <stdint.h>  // *** CRC: для uint16_t, uint8_t и т.п.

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

// Кнопка на пине D2, используем INPUT_PULLUP: нажатие = LOW
const int PIN_BTN = 2;

// Состояние кнопки в предыдущем цикле (для детекции фронта нажатия)
bool last_btn_state = HIGH;

// Текущее (по нашему мнению) состояние синего LED STM32.
// Мы его не считываем по ножке, поэтому просто храним локально.
bool work_stm32_state = false; 

// ------- Вспышки RX/TX на матрице -------
// При каждом принятом/переданном байте зажигаем соответствующий пиксель
// на короткое время FLASH_TIME_MS мс.
bool     rx_flash_active   = false;   // сейчас RX‑пиксель горит?
uint32_t rx_flash_deadline = 0;       // момент времени, когда нужно погасить RX
bool     tx_flash_active   = false;   // сейчас TX‑пиксель горит?
uint32_t tx_flash_deadline = 0;       // момент времени, когда нужно погасить TX
const uint32_t FLASH_TIME_MS = 80;    // длительность вспышки, мс

// Состояние «рабочего» светодиода на матрице (пиксель WORK)
bool work_led_on = false;

// Буфер 8×12 для матрицы: 8 строк (Y), 12 столбцов (X)
// frame[row][col] = 0/1
uint8_t frame[8][12];  // [row][col]

// ================= CRC16-CCITT (как на STM32) =================
// CRC для кадров формата [0x55][CMD][CRC_L][CRC_H].
// Считаем CRC по байту CMD, полином 0x1021, начальное значение 0xFFFF.

uint16_t CRC16_CCITT(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xFFFF;  // начальное значение

  for (uint16_t i = 0; i < length; i++)
  {
    // XOR старшего байта CRC с очередным байтом данных
    crc ^= (uint16_t)data[i] << 8;
    // Прогоняем каждый бит через сдвиговый регистр с полиномом
    for (uint8_t b = 0; b < 8; b++)
    {
      if (crc & 0x8000)           // если старший бит установлен
        crc = (crc << 1) ^ 0x1021; // сдвиг и XOR с полиномом
      else
        crc = (crc << 1);         // просто сдвиг, если старший бит = 0
    }
  }

  return crc;
}

// ================= FSM приёма кадров по Serial1 =================
// Принимаем короткие кадры: [0x55][CMD][CRC_L][CRC_H].
// Здесь конечный автомат по байтам: ждём STX, CMD, CRC_L, CRC_H.

// *** CRC: состояния автомата для кадров [0x55][CMD][CRC_L][CRC_H]
enum UartRxState {
  RX_WAIT_STX,   // ждём стартовый байт 0x55
  RX_WAIT_CMD,   // получили 0x55, ждём байт команды
  RX_WAIT_CRC_L, // ждём младший байт CRC
  RX_WAIT_CRC_H  // ждём старший байт CRC
};

UartRxState u3_rx_state = RX_WAIT_STX; // текущее состояние автомата
uint8_t     u3_rx_cmd   = 0;           // принятая команда
uint8_t     u3_rx_crc_l = 0;           // принятый младший байт CRC

// ===== работа с матрицей =====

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
  rx_flash_deadline = millis() + FLASH_TIME_MS;  // запоминаем время выключения
  rx_flash_active   = true;                      // помечаем, что вспышка активна
  updateMatrix();                                // обновляем матрицу
}

// Короткая вспышка TX‑пикселя при передаче байта по Serial1.
void flashTx()
{
  setPixel(TX_COL, TX_ROW, true);                // зажигаем TX
  tx_flash_deadline = millis() + FLASH_TIME_MS;  // время выключения
  tx_flash_active   = true;                      // флаг активности
  updateMatrix();                                // обновляем матрицу
}

// ================= Отправка кадра на STM32 =================
// Вместо «сырых» байтов по Serial1 отправляем короткий кадр:
// [0x55][CMD][CRC_L][CRC_H]
// CRC16-CCITT считаем по одному байту CMD.

// *** CRC: отправка кадра [0x55][CMD][CRC_L][CRC_H] вместо одиночного байта
void Serial1_SendFrame(uint8_t cmd)
{
  uint8_t frame_bytes[4];
  frame_bytes[0] = 0x55;  // стартовый байт
  frame_bytes[1] = cmd;   // команда

  // Считаем CRC по байту команды
  uint16_t crc = CRC16_CCITT(&frame_bytes[1], 1);
  frame_bytes[2] = (uint8_t)(crc & 0xFF);  // CRC_L (младший байт)
  frame_bytes[3] = (uint8_t)(crc >> 8);    // CRC_H (старший байт)

  // Отправляем весь кадр в UART
  Serial1.write(frame_bytes, 4);

  // Индикация передачи — вспышка TX на матрице
  flashTx();

  // Лог в USB Serial для отладки
  Serial.print("ARD -> STM32: send CMD='");
  Serial.write(cmd);
  Serial.print("' CRC=0x");
  Serial.println(crc, HEX);
}

// (опционально) Если тестировать bad CRC с Arduino:
// void Serial1_SendFrame_BadCrc(uint8_t cmd) { ... }

// ================= Обработка команды от STM32 (после CRC OK) =================
// Здесь простой «протокол» на символах:
// 'A'/'a' — состояние LED STM32,
// 'B'/'b' — управление WORK на матрице Arduino,
// 'S' — запрос статуса.

// *** CRC: сюда передаём уже проверенный CMD
void handleCommandFromSTM32(uint8_t cmd)
{
  switch (cmd) {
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
      // STM32 запрашивает статус: печатаем состояние WORK_ARD
      Serial.print("STM32->ARD: 'S': status request, WORK_ARD=");
      Serial.println(work_led_on ? "ON" : "OFF");
      // Здесь при желании можно отправить что‑то обратно кадром
      break;

    default:
      // Неизвестная команда — только логируем
      Serial.print("STM32->ARD CMD: unknown '");
      Serial.write(cmd);
      Serial.println("' (ignored)");
      break;
  }
}

// === Приём от STM32 по Serial1 с CRC ===
// Читаем все доступные байты из Serial1, крутим FSM.
// Когда кадр собран и CRC совпадает — вызываем handleCommandFromSTM32().

void handleSerial1Rx() {
  while (Serial1.available()) {
    uint8_t b = (uint8_t)Serial1.read();

    // Вспышка RX‑пикселя на матрице при каждом принятом байте
    flashRx();

    switch (u3_rx_state) {
      case RX_WAIT_STX:
        // Ждём стартовый байт 0x55
        if (b == 0x55) {
          u3_rx_state = RX_WAIT_CMD;  // переходим к приёму команды
        }
        break;

      case RX_WAIT_CMD:
        // Принимаем байт команды
        u3_rx_cmd = b;
        u3_rx_state = RX_WAIT_CRC_L; // дальше ждём младший байт CRC
        break;

      case RX_WAIT_CRC_L:
        // Принимаем младший байт CRC
        u3_rx_crc_l = b;
        u3_rx_state = RX_WAIT_CRC_H; // дальше ждём старший байт CRC
        break;

      case RX_WAIT_CRC_H: {
        // Принимаем старший байт CRC и проверяем всё вместе
        uint8_t  crc_l  = u3_rx_crc_l;
        uint8_t  crc_h  = b;
        // Собираем 16‑битное значение из двух байтов
        uint16_t crc_rx = (uint16_t)crc_l | ((uint16_t)crc_h << 8);
        // Пересчитываем CRC по принятому байту команды
        uint16_t crc_calc = CRC16_CCITT(&u3_rx_cmd, 1);

        if (crc_rx == crc_calc) {
          // CRC совпало — обрабатываем команду
          handleCommandFromSTM32(u3_rx_cmd);
        } else {
          // Ошибка CRC — логируем расхождение
          Serial.print("STM32->ARD: CRC FAIL for CMD='");
          Serial.write(u3_rx_cmd);
          Serial.print("' rx=0x");
          Serial.print(crc_rx, HEX);
          Serial.print(" calc=0x");
          Serial.println(crc_calc, HEX);
        }

        // В любом случае после кадра возвращаемся к ожиданию STX
        u3_rx_state = RX_WAIT_STX;
        break;
      }

      default:
        // Защита от некорректных состояний
        u3_rx_state = RX_WAIT_STX;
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
    rx_flash_active = false;            // больше не активна
    setPixel(RX_COL, RX_ROW, false);    // гасим пиксель RX
    updateMatrix();                     // обновляем матрицу
  }

  // TX‑вспышка
  if (tx_flash_active && (int32_t)(now - tx_flash_deadline) >= 0) {
    tx_flash_active = false;            // больше не активна
    setPixel(TX_COL, TX_ROW, false);    // гасим пиксель TX
    updateMatrix();                     // обновляем матрицу
  }
}

// === Кнопка: отправка 'A'/'a' кадрами ===
// На каждое нажатие кнопки (фронт HIGH->LOW) по очереди отправляем
// команду 'A' (включить LED STM32) или 'a' (выключить).
// Локальная переменная work_stm32_state считает, что сейчас на STM32.

void handleButton() {
  bool btn = digitalRead(PIN_BTN);  // текущее состояние кнопки

  // Обнаружение нажатия: раньше было HIGH, сейчас LOW
  if (last_btn_state == HIGH && btn == LOW) {
    char ch;

    if (!work_stm32_state) {
      // По нашему мнению, STM32 LED сейчас ВЫКЛ → включаем
      ch = 'A';
      work_stm32_state = true;
    } else {
      // По нашему мнению, STM32 LED сейчас ВКЛ → выключаем
      ch = 'a';
      work_stm32_state = false;
    }

    // Отправляем команду как кадр с CRC
    Serial1_SendFrame((uint8_t)ch);
    Serial.print("ARD Button -> STM32: '");
    Serial.print(ch);
    Serial.println("' (with CRC)");
  }

  // Запоминаем состояние для следующей итерации
  last_btn_state = btn;
}

// === USB → STM32: тоже кадрами ===
// Всё, что пользователь вводит в Serial Monitor по USB (кроме \r/\n),
// отправляем на STM32 как CMD в кадре [0x55][CMD][CRC_L][CRC_H].

void handleUsbSerial() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r' || ch == '\n') continue; // игнорируем переводы строки

    // Отправляем этот символ STM32 как команду
    Serial1_SendFrame((uint8_t)ch);
    Serial.print("USB -> STM32: '");
    Serial.print(ch);
    Serial.println("' (with CRC)");
  }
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

  Serial.println("Arduino UNO R4 WiFi ready (matrix LEDs, CRC link)");
}

void loop() {
  handleSerial1Rx();   // приём от STM32, вспышка RX, CRC‑проверка и реакция
  handleFlashLeds();   // гашение вспышек RX/TX по таймеру
  handleButton();      // обработка кнопки и отправка команд 'A'/'a'
  handleUsbSerial();   // пересылка команд с USB на STM32 (через CRC‑кадры)
}