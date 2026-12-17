const int freqPot = A0;
const int dutyPot = A1;
const int pwmPin = 9;
const int buttonPin = 2;

// Частота: f = 16e6 / (2 * 64 * ICR1) = 125000 / ICR1
const unsigned int ICR1_MIN = 156;   // ~800 Гц
const unsigned int ICR1_MAX = 6250;  // 20 Гц

// Единица множителя: 100 = x1.0
const unsigned int MULT_SCALE = 100;

// 1. Шаг режима: длительность + множитель частоты
struct Step {
  const unsigned int duration;  // мс
  const unsigned int mult;      // множитель частоты, MULT_SCALE = x1.0
};

// 2. Режимы: пары { время, множитель }
const Step mode0[] = { { 1000, 100 } };
const Step mode1[] = { { 300, 100 }, { 100, 200 } };
const Step mode2[] = { { 500, 100 }, { 100, 50 }, { 200, 200 }, { 100, 100 }, { 200, 400 }, { 200, 100 } };
const Step mode3[] = { { 100, 100 }, { 100, 200 }, { 300, 100 }, { 200, 50 } };

// 3. Автоматически упаковываем массивы в структуру с подсчетом длины через sizeof
// Макрос С_ARRAY_LEN автоматически считает количество элементов в массиве
#define C_ARRAY_LEN(x) (sizeof(x) / sizeof(x[0]))

struct Mode {
  const Step* steps;  // Указатель на массив шагов
  const int length;   // Длина этого массива
};

Mode modes[] = {
  { mode0, C_ARRAY_LEN(mode0) },
  { mode1, C_ARRAY_LEN(mode1) },
  { mode2, C_ARRAY_LEN(mode2) },
  { mode3, C_ARRAY_LEN(mode3) }
};

// Автоматически считаем общее количество режимов в списке
const int totalModes = C_ARRAY_LEN(modes);

int currentMode = 0;
int currentStep = 0;
unsigned long prevTime = 0;

unsigned int lastIcr = 0;
unsigned int lastOcr = 0;

bool lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;

void setup() {
  pinMode(pwmPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);

  TCCR1A = 0;
  TCCR1B = 0;
  TCNT1 = 0;

  TCCR1A |= (1 << COM1A1);
  TCCR1B |= (1 << WGM13);
  TCCR1B |= (1 << CS11) | (1 << CS10);  // Предделитель 64
}

void loop() {
  // --- 1. ОБРАБОТКА КНОПКИ ---
  bool reading = digitalRead(buttonPin);
  if (reading != lastButtonState) {
    if (millis() - lastDebounceTime > 50) {
      if (reading == LOW) {
        currentMode++;
        if (currentMode >= totalModes) currentMode = 0;

        currentStep = 0;
        prevTime = millis();
      }
      lastDebounceTime = millis();
    }
  }
  lastButtonState = reading;

  // --- 2. ЛОГИКА ТАЙМЕРА РЕЖИМОВ (Автоматическая) ---
  unsigned long currentMillis = millis();

  // Берем длительность текущего шага из структуры
  unsigned long stepDuration = modes[currentMode].steps[currentStep].duration;

  if (currentMillis - prevTime >= stepDuration) {
    prevTime = currentMillis;
    currentStep++;

    // Проверка конца массива теперь использует modes[currentMode].length
    if (currentStep >= modes[currentMode].length) {
      currentStep = 0;
    }
  }

  // --- 3. ЧТЕНИЕ ПОТЕНЦИОМЕТРОВ И УПРАВЛЕНИЕ ШИМ ---
  int rawFreq = analogRead(freqPot);
  // Опорная частота с потенциометра: 40 Гц (3125) до 400 Гц (313)
  unsigned int baseIcr = map(rawFreq, 0, 1023, 3125, 313);

  // Множитель текущего шага (0 = пауза)
  unsigned int mult = modes[currentMode].steps[currentStep].mult;

  // Чем больше множитель, тем меньше ICR1: частота = опорная * mult / MULT_SCALE
  unsigned int icrValue = baseIcr;
  if (mult > 0) {
    unsigned long scaled = (unsigned long)baseIcr * MULT_SCALE / mult;
    if (scaled < ICR1_MIN) scaled = ICR1_MIN;
    if (scaled > ICR1_MAX) scaled = ICR1_MAX;
    icrValue = (unsigned int)scaled;
  }

  if (icrValue != lastIcr) {
    OCR1A = 0;  // Исключаем OCR1A > ICR1 при смене частоты
    lastOcr = 0;
    ICR1 = icrValue;
    lastIcr = icrValue;
  }

  int rawDuty = analogRead(dutyPot);
  float dutyRatio = rawDuty / 1023.0;
  float nonLinearDuty = dutyRatio * dutyRatio;

  unsigned int maxSafeDuty = (icrValue * 3) / 4;  // 75%
  unsigned int ocrValue = (mult == 0) ? 0 : (unsigned int)(nonLinearDuty * maxSafeDuty);

  if (ocrValue != lastOcr) {
    OCR1A = ocrValue;
    lastOcr = ocrValue;
  }
}
