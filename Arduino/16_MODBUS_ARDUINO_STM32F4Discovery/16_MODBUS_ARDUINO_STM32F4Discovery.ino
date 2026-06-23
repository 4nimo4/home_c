#include <Arduino_LED_Matrix.h>
#include <stdint.h>

// ===================== Конфигурация =====================

// Объект для работы с встроенной 8×12 светодиодной матрицей UNO R4 WiFi
ArduinoLEDMatrix matrix;

// Координаты пикселей на матрице для индикации RX/TX/WORK
const uint8_t RX_COL   = 0;
const uint8_t RX_ROW   = 0;

const uint8_t TX_COL   = 0;
const uint8_t TX_ROW   = 2;

const uint8_t WORK_COL = 4;
const uint8_t WORK_ROW = 3;

// Кнопка (на UNO R4 WiFi можно использовать любой цифровой пин; здесь D2)
const int PIN_BTN = 2;

// Состояние кнопки при прошлом опросе (для детекции фронта/спада)
bool last_btn_state = HIGH;

// Флаги и тайминги вспышек RX/TX на матрице
bool     rx_flash_active   = false;
uint32_t rx_flash_deadline = 0;
bool     tx_flash_active   = false;
uint32_t tx_flash_deadline = 0;
const uint32_t FLASH_TIME_MS = 80;  // длительность вспышки, мс

// Текущее состояние «рабочего светодиода» на матрице (WORK‑точка)
bool work_led_on = false;

// Буфер 8×12 для матрицы, который будет передаваться в renderBitmap()
// frame[row][col]: row = 0..7, col = 0..11
uint8_t frame[8][12];  // [row][col]

// ===================== Modbus RTU =====================

// Адрес Modbus‑slave (этот Arduino будет отвечать как устройство с адресом 1)
const uint8_t MB_SLAVE_ADDR = 1;

// Максимальное число поддерживаемых holding‑регистров
#define MB_HOLDING_REGS  8

// Массив holding‑регистров (HR0..HR7)
// HR[0] и HR[1] используются в примере, остальные можно задействовать по желанию
uint16_t mb_hr[MB_HOLDING_REGS];

// Буфер приёма Modbus‑кадра
#define MB_RX_BUF_SIZE 64
uint8_t  mb_rx[MB_RX_BUF_SIZE];
uint16_t mb_rx_len = 0;

// Простейшая машина состояний приёмника Modbus (по паузе между байтами)
// Для учебной задачи не используем точные тайминги 3.5T, а работаем с миллисекундами.
enum MbRxState {
  MB_RX_IDLE,      // ничего не принимаем, ожидаем начало нового кадра
  MB_RX_IN_FRAME   // в процессе приёма кадра
};

MbRxState mb_rx_state = MB_RX_IDLE;
uint32_t  mb_last_byte_time = 0;             // время прихода последнего байта
const uint32_t MB_INTERFRAME_TIMEOUT_MS = 20;  // пауза > этого → новый кадр

// ===================== Вспомогательные функции для матрицы =====================

/**
 * @brief  Установить/сбросить пиксель в локальном буфере frame.
 *
 * Физически на матрицу изменения уйдут только после вызова updateMatrix().
 *
 * @param col  Номер столбца (0..11)
 * @param row  Номер строки (0..7)
 * @param on   true – пиксель зажечь, false – погасить
 */
void setPixel(uint8_t col, uint8_t row, bool on)
{
  if (col > 11 || row > 7) return;
  frame[row][col] = on ? 1 : 0;
}

/**
 * @brief  Перерисовать матрицу на основе содержимого буфера frame.
 *
 * Вызывать после изменений в frame, чтобы они отобразились на реальной матрице.
 */
void updateMatrix()
{
  matrix.renderBitmap(frame, 8, 12);
}

/**
 * @brief  Включить/выключить «рабочий» светодиод (WORK‑точку) на матрице.
 *
 * @param on  true – включить, false – выключить
 */
void turnWorkLed(bool on)
{
  work_led_on = on;
  setPixel(WORK_COL, WORK_ROW, on);
  updateMatrix();
}

/**
 * @brief  Короткая вспышка «RX‑точки» на матрице (приём байта с STM32).
 */
void flashRx()
{
  setPixel(RX_COL, RX_ROW, true);
  rx_flash_deadline = millis() + FLASH_TIME_MS;
  rx_flash_active   = true;
  updateMatrix();
}

/**
 * @brief  Короткая вспышка «TX‑точки» на матрице (передача байтов к STM32).
 */
void flashTx()
{
  setPixel(TX_COL, TX_ROW, true);
  tx_flash_deadline = millis() + FLASH_TIME_MS;
  tx_flash_active   = true;
  updateMatrix();
}

/**
 * @brief  Обслуживание вспышек RX/TX – гасит точки по истечении FLASH_TIME_MS.
 *
 * Вызывать регулярно из loop().
 */
void handleFlashLeds()
{
  uint32_t now = millis();

  if (rx_flash_active && (int32_t)(now - rx_flash_deadline) >= 0) {
    rx_flash_active = false;
    setPixel(RX_COL, RX_ROW, false);
    updateMatrix();
  }

  if (tx_flash_active && (int32_t)(now - tx_flash_deadline) >= 0) {
    tx_flash_active = false;
    setPixel(TX_COL, TX_ROW, false);
    updateMatrix();
  }
}

// ===================== CRC16 Modbus =====================

/**
 * @brief  CRC16 Modbus (полином 0xA001, начальное значение 0xFFFF).
 *
 * Стандартный алгоритм «Modbus RTU CRC16», совместимый с реализацией на STM32.
 *
 * @param data    Указатель на массив данных
 * @param length  Количество байт для расчёта CRC
 *
 * @return Вычисленный CRC16 (младший байт идёт первым в Modbus‑кадре).
 */
uint16_t Modbus_CRC16(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xFFFF;

  for (uint16_t i = 0; i < length; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) {
      if (crc & 0x0001) {
        crc >>= 1;
        crc ^= 0xA001;
      } else {
        crc >>= 1;
      }
    }
  }

  return crc;
}

// ===================== Отправка Modbus-ответа =====================

/**
 * @brief  Отправка Modbus‑ответа по Serial1.
 *
 * На вход подаётся «голый» кадр без CRC:
 *   frame: [addr][func][data...]
 *   len:   количество байт без учёта CRC
 *
 * Функция:
 *   - копирует frame во временный буфер out;
 *   - считает CRC и дописывает его в конец;
 *   - отправляет весь кадр по Serial1;
 *   - вызывает flashTx() для визуальной индикации передачи;
 *   - пишет краткий лог в USB‑Serial.
 */
void Modbus_SendResponse(const uint8_t *frame, uint16_t len)
{
  uint8_t out[MB_RX_BUF_SIZE];
  if (len + 2 > MB_RX_BUF_SIZE) return;

  for (uint16_t i = 0; i < len; i++)
    out[i] = frame[i];

  uint16_t crc = Modbus_CRC16(frame, len);
  out[len]     = (uint8_t)(crc & 0xFF);
  out[len + 1] = (uint8_t)(crc >> 8);

  Serial1.write(out, len + 2);
  flashTx();

  // Отладочный лог в USB‑порт (Serial)
  Serial.print("ARD: Modbus response, len=");
  Serial.println(len + 2);
}

/**
 * @brief  Отправка Modbus‑исключения (exception‑response).
 *
 * Формат exception‑ответа:
 *   [addr][func|0x80][excCode][CRC_L][CRC_H]
 *
 * Примеры excCode:
 *   0x01 – Illegal Function
 *   0x02 – Illegal Data Address
 *   0x03 – Illegal Data Value
 *
 * @param addr     Адрес slave
 * @param func     Код функции (без 0x80)
 * @param excCode  Код исключения
 */
void Modbus_SendException(uint8_t addr, uint8_t func, uint8_t excCode)
{
  uint8_t frame[3];
  frame[0] = addr;
  frame[1] = func | 0x80;
  frame[2] = excCode;
  Modbus_SendResponse(frame, 3);
}

// ===================== Обработка полученного Modbus-запроса =====================

/**
 * @brief  Разбор и обработка одного принятого Modbus‑кадра.
 *
 * Ожидается полный пакет вида:
 *   [addr][func][data...][CRC_L][CRC_H]
 *
 * Функции:
 *   - проверка длины;
 *   - проверка адреса (наш адрес или широковещательный 0);
 *   - проверка CRC;
 *   - поддержка функции 0x03 (Read Holding Registers);
 *   - генерация нормального ответа или exception‑ответа.
 *
 * @param buf  Указатель на буфер с принятым кадром
 * @param len  Фактическая длина кадра в байтах
 */
void Modbus_ProcessFrame(const uint8_t *buf, uint16_t len)
{
  if (len < 4) {
    Serial.println("ARD: MB frame too short");
    return;
  }

  // Проверка адреса: обслуживаем только наш адрес или, при желании, широковещательный 0
  uint8_t addr = buf[0];
  if (addr != MB_SLAVE_ADDR && addr != 0) {
    // не наш кадр (0 = широковещательный, здесь мы его игнорируем)
    return;
  }

  // Проверка CRC (последние 2 байта – принятый CRC)
  uint16_t crc_recv = (uint16_t)buf[len - 2] | ((uint16_t)buf[len - 1] << 8);
  uint16_t crc_calc = Modbus_CRC16(buf, len - 2);

  if (crc_recv != crc_calc) {
    Serial.print("ARD: MB CRC FAIL, recv=0x");
    Serial.print(crc_recv, HEX);
    Serial.print(" calc=0x");
    Serial.println(crc_calc, HEX);
    return;
  }

  uint8_t func = buf[1];

  if (func == 0x03) {
    // ---- Read Holding Registers (0x03) ----
    if (len < 8) {
      Serial.println("ARD: MB F03 len<8");
      return;
    }

    // Адрес первого регистра и количество запрашиваемых регистров
    uint16_t start = (uint16_t)buf[2] << 8 | buf[3];
    uint16_t qty   = (uint16_t)buf[4] << 8 | buf[5];

    Serial.print("ARD: MB F03 req start=");
    Serial.print(start);
    Serial.print(" qty=");
    Serial.println(qty);

    // Проверка диапазона: чтобы не выйти за пределы массива mb_hr[]
    if (qty == 0 || qty > MB_HOLDING_REGS || (start + qty) > MB_HOLDING_REGS) {
      // Illegal Data Address (0x02)
      Modbus_SendException(addr, func, 0x02);
      return;
    }

    // Готовим ответ: [addr][func][byteCount][данные регистров...]
    uint8_t rsp[3 + MB_HOLDING_REGS * 2];
    rsp[0] = addr;
    rsp[1] = func;
    rsp[2] = (uint8_t)(qty * 2);  // byteCount = число байт данных = qty * 2

    // Заполняем данные: каждый регистр – 2 байта [Hi][Lo]
    for (uint16_t i = 0; i < qty; i++) {
      uint16_t regVal = mb_hr[start + i];
      rsp[3 + 2 * i]     = (uint8_t)(regVal >> 8);
      rsp[3 + 2 * i + 1] = (uint8_t)(regVal & 0xFF);
    }

    Modbus_SendResponse(rsp, (uint16_t)(3 + qty * 2));
  }
  else {
    // Неподдерживаемая функция → Illegal Function (0x01)
    Modbus_SendException(addr, func, 0x01);
  }
}

// ===================== Приём по Serial1 (Modbus) =====================

/**
 * @brief  Приём и сборка Modbus‑кадров по Serial1.
 *
 * Логика:
 *   - читаем все доступные байты из Serial1;
 *   - используем простой таймаут MB_INTERFRAME_TIMEOUT_MS между байтами
 *     как признак конца кадра;
 *   - при переполнении буфера сбрасываемся в IDLE;
 *   - когда считаем, что кадр закончился и длина >= 4 – вызываем Modbus_ProcessFrame().
 */
void handleSerial1Rx()
{
  uint32_t now = millis();

  while (Serial1.available()) {
    uint8_t b = (uint8_t)Serial1.read();
    flashRx();  // вспышка по каждому принятому байту

    // простой детектор разрыва кадра по паузе
    if (mb_rx_state == MB_RX_IDLE) {
      // Начинаем новый кадр
      mb_rx_len = 0;
      mb_rx_state = MB_RX_IN_FRAME;
    } else {
      // Уже в процессе приёма кадра
      if ((now - mb_last_byte_time) > MB_INTERFRAME_TIMEOUT_MS) {
        // Пауза слишком длинная — предыдущий кадр закончился
        if (mb_rx_len >= 4) {
          Modbus_ProcessFrame(mb_rx, mb_rx_len);
        }
        mb_rx_len = 0;
        mb_rx_state = MB_RX_IN_FRAME;
      }
    }

    mb_last_byte_time = now;

    // Копим байты в буфере, пока не переполнится
    if (mb_rx_len < MB_RX_BUF_SIZE) {
      mb_rx[mb_rx_len++] = b;
    } else {
      // Переполнение — сбрасываем состояние
      mb_rx_len = 0;
      mb_rx_state = MB_RX_IDLE;
    }
  }

  // Если в течение некоторого времени новые байты не приходят,
  // а в буфере что‑то есть — считаем кадр завершённым и разбираем его.
  if (mb_rx_state == MB_RX_IN_FRAME &&
      (now - mb_last_byte_time) > MB_INTERFRAME_TIMEOUT_MS &&
      mb_rx_len >= 4) {
    Modbus_ProcessFrame(mb_rx, mb_rx_len);
    mb_rx_len = 0;
    mb_rx_state = MB_RX_IDLE;
  }
}

// ===================== Кнопка (управление WORK-LED локально) =====================

/**
 * @brief  Обработка локальной кнопки для управления WORK‑светодиодом.
 *
 * При фронте нажатия (переход HIGH -> LOW для INPUT_PULLUP)
 * инвертируется состояние work_led_on и обновляется матрица.
 */
void handleButton()
{
  bool btn = digitalRead(PIN_BTN);

  if (last_btn_state == HIGH && btn == LOW) {
    // фронт нажатия (кнопка нажата)
    turnWorkLed(!work_led_on);
    Serial.print("ARD Button: WORK_ARD=");
    Serial.println(work_led_on ? "ON" : "OFF");
  }

  last_btn_state = btn;
}

// ===================== Обновление holding-регистров =====================

/**
 * @brief  Заполнение holding‑регистров актуальными значениями.
 *
 * В примере:
 *   HR[0] = счётчик секунд (millis()/1000)
 *   HR[1] = состояние рабочего светодиода (0 или 1)
 * Остальные регистры можно заполнить любыми другими данными (температура, флаги и т.п.).
 */
void updateHoldingRegisters()
{
  // HR[0] = счётчик секунд
  mb_hr[0] = (uint16_t)(millis() / 1000);

  // HR[1] = состояние рабочего светодиода (0/1)
  mb_hr[1] = work_led_on ? 1 : 0;

  // остальные по желанию (0..)
}

// ===================== SETUP / LOOP =====================

/**
 * @brief  Инициализация Arduino UNO R4 WiFi как Modbus RTU slave.
 *
 * Действия:
 *   - настройка кнопки (INPUT_PULLUP);
 *   - запуск USB‑Serial (для логов) на 115200;
 *   - запуск Serial1 (линк к STM32) также на 115200;
 *   - инициализация LED‑матрицы и очистка экрана;
 *   - начальное состояние WORK‑светодиода (выключен);
 *   - вывод приветственного сообщения в USB‑консоль.
 */
void setup()
{
  pinMode(PIN_BTN, INPUT_PULLUP);

  Serial.begin(115200);   // USB к ПК (логирование)
  Serial1.begin(115200);  // Линк к STM32 (TX1/RX1 – Modbus RTU)

  matrix.begin();

  // Полная очистка матрицы (обнуляем буфер и отправляем его)
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 12; c++)
      frame[r][c] = 0;
  updateMatrix();

  // WORK‑светодиод выключен по умолчанию
  turnWorkLed(false);

  Serial.println("Arduino UNO R4 WiFi Modbus RTU slave ready");
}

/**
 * @brief  Главный цикл Arduino‑приложения.
 *
 * Внутри:
 *   - обновление значений holding‑регистров (каждый проход цикла);
 *   - приём и разбор Modbus‑запросов по Serial1;
 *   - обслуживание вспышек RX/TX на матрице;
 *   - локальная обработка кнопки (управление WORK‑светодиодом).
 */
void loop()
{
  updateHoldingRegisters();  // обновляем значения регистров для Modbus‑ответов

  handleSerial1Rx();         // приём/разбор Modbus по Serial1
  handleFlashLeds();         // гашение RX/TX‑индикаторов по таймеру
  handleButton();            // локальное управление WORK‑светодиодом кнопкой
}