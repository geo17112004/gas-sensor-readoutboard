// ============================================================
// Gas Sensor Resistance Readout Board
// 3-Channel Improved Howland Current Pump
// Auto-ranging | Disconnect Detection | Gas Monitoring
// Version 3.0 — Production Ready
// ============================================================

// --- Pin Definitions ---
// CH1 Gear Select
#define CH1_G1  8
#define CH1_G2  9
#define CH1_G3  10
// CH2 Gear Select
#define CH2_G1  5
#define CH2_G2  6
#define CH2_G3  7
// CH3 Gear Select
#define CH3_G1  2
#define CH3_G2  3
#define CH3_G3  4

// ADC Pins
#define ADC_CH1 A0
#define ADC_CH2 A1
#define ADC_CH3 A2

// --- Hardware Constants ---
const float VIN         = 0.443;   // Measured VIN at VIN node (Volts) // 0.3V for arduino giaga R1
const float VREF        = 5.0;     // Arduino ADC reference voltage // 3.3V for arduino giga R1
const int   ADC_MAX     = 1023;    // 10-bit ADC maximum count // 10^16 for arduino giga R1
const int   NUM_CH      = 3;       // Number of channels

// CD4066BE on-resistance compensation
// Measured or typical value at VDD=5V
const float RON         = 80.0;    // Ohms — update if measured differently

// Effective Rsense per gear including Ron
const float RSENSE[3] = {
  1000000.0 + RON,   // Gear 1 — 1MΩ + Ron (Ron negligible here)
  10000.0   + RON,   // Gear 2 — 10kΩ + Ron (~0.8% correction)
  100.0     + RON    // Gear 3 — 100Ω + Ron (~80% correction — critical!)
};

// Gear names for display
const char* GEAR_NAME[3] = {"G1(1MΩ)", "G2(10kΩ)", "G3(100Ω)"};

// --- Timing Constants ---
const int SETTLE_MS       = 100;   // Settle time after gear switch (ms)
const int DEAD_TIME_MS    = 10;    // Dead time between gear off and on (ms)
const int AVG_SAMPLES     = 16;    // Samples to average per reading
const int AVG_DELAY_MS    = 2;     // Delay between averaged samples (ms)
const int LOOP_DELAY_MS   = 1000;  // Main loop interval (ms)
const int STARTUP_DELAY   = 1500;  // Power supply stabilisation (ms)

// --- ADC Thresholds ---
// Reading in valid range: ADC_TOO_LOW < ADC < ADC_TOO_HIGH
const int ADC_TOO_LOW     = 5;     // Below this → go up one gear 
const int ADC_TOO_HIGH    = 978;   // Above this → go down one gear
const int ADC_CEILING     = 1010;  // Safety → immediately drop gear
const int ADC_FLOOR       = 2;     // Below this in Gear 3 → possible short

// --- Hysteresis ---
// Must be out of range for N consecutive readings before switching gear
// Prevents oscillating at gear boundaries
const int HYST_UP         = 5;     // Consecutive low readings before going up
const int HYST_DOWN       = 5;     // Consecutive high readings before going down
const int DISCONNECT_READS = 4;    // Consecutive ceiling readings at Gear1 → disconnected

// --- Gear Pin Table [channel][gear] ---
const int GEAR_PINS[3][3] = {
  {CH1_G1, CH1_G2, CH1_G3},
  {CH2_G1, CH2_G2, CH2_G3},
  {CH3_G1, CH3_G2, CH3_G3}
};

// --- ADC Pin Table ---
const int ADC_PINS[3] = {ADC_CH1, ADC_CH2, ADC_CH3};

// --- Channel State ---
int   currentGear[3]       = {0, 0, 0};   // All start at Gear 1
int   lowCount[3]          = {0, 0, 0};   // Hysteresis counter — too low
int   highCount[3]         = {0, 0, 0};   // Hysteresis counter — too high
int   disconnectCount[3]   = {0, 0, 0};   // Consecutive disconnected reads
bool  isConnected[3]       = {false, false, false}; // Start as unknown
float lastResistance[3]    = {0, 0, 0};   // Last valid resistance reading
bool  gearJustChanged[3]   = {false, false, false};

// ============================================================
// FUNCTION: Set gear safely for a channel
// Always deactivates all gears before activating new one
// Dead time prevents momentary overlap
// ============================================================
void setGear(int ch, int gear) {
  // Safety — deactivate all gears first
  digitalWrite(GEAR_PINS[ch][0], LOW);
  digitalWrite(GEAR_PINS[ch][1], LOW);
  digitalWrite(GEAR_PINS[ch][2], LOW);

  // Dead time — ensure switches fully open before closing new one
  delay(DEAD_TIME_MS);

  // Activate requested gear
  if (gear >= 0 && gear <= 2) {
    digitalWrite(GEAR_PINS[ch][gear], HIGH);
    currentGear[ch]      = gear;
    gearJustChanged[ch]  = true;
  }
}

// ============================================================
// FUNCTION: Read averaged ADC for a channel
// Multiple samples reduce noise
// ============================================================
int readADC(int ch) {
  long sum = 0;
  for (int i = 0; i < AVG_SAMPLES; i++) {
    sum += analogRead(ADC_PINS[ch]);
    delay(AVG_DELAY_MS);
  }
  return (int)(sum / AVG_SAMPLES);
}

// ============================================================
// FUNCTION: Calculate resistance from ADC reading
// Includes Ron compensation via RSENSE array
// ============================================================
float calcResistance(int adcCount, int gear) {
  if (adcCount <= ADC_FLOOR) return -1.0;
  float voltage  = (adcCount / (float)ADC_MAX) * VREF;
  float i_inject = VIN / RSENSE[gear];
  return voltage / i_inject;
}

// ============================================================
// FUNCTION: Format resistance for serial output
// Auto-selects unit (Ω, kΩ, MΩ)
// ============================================================
String formatR(float r) {
  if (r < 0)          return "INVALID        ";
  if (r >= 1000000.0) return String(r / 1000000.0, 4) + " MOhm";
  if (r >= 1000.0)    return String(r / 1000.0,    3) + " kOhm";
  return               String(r,                    2) + " Ohm ";
}

// ============================================================
// FUNCTION: Auto-range a single channel
// Manages gear switching with hysteresis
// Returns true if gear was changed
// ============================================================
bool autoRange(int ch, int adc) {
  bool changed = false;

  // --- SAFETY: ADC at ceiling → immediately drop one gear ---
  if (adc >= ADC_CEILING) {
    if (currentGear[ch] > 0) {
      Serial.print("[CH"); Serial.print(ch + 1);
      Serial.println("] SAFETY: ADC ceiling — dropping gear immediately");
      setGear(ch, currentGear[ch] - 1);
      lowCount[ch]       = 0;
      highCount[ch]      = 0;
      disconnectCount[ch]= 0;
      delay(SETTLE_MS);
      return true;
    } else {
      // Gear 1 and still at ceiling → disconnected
      disconnectCount[ch]++;
      highCount[ch] = 0;
      lowCount[ch]  = 0;
      if (disconnectCount[ch] >= DISCONNECT_READS) {
        if (isConnected[ch]) {
          Serial.print("[CH"); Serial.print(ch + 1);
          Serial.println("] Sensor disconnected");
        }
        isConnected[ch]      = false;
        disconnectCount[ch]  = 0;
      }
      return false;
    }
  }

  // --- Reading too LOW → need more current → go UP one gear ---
  if (adc < ADC_TOO_LOW) {
    lowCount[ch]++;
    highCount[ch]       = 0;
    disconnectCount[ch] = 0;

    if (lowCount[ch] >= HYST_UP) {
      lowCount[ch] = 0;

      if (currentGear[ch] < 2) {
        // Go up one gear
        int prevGear = currentGear[ch];
        setGear(ch, currentGear[ch] + 1);
        Serial.print("[CH"); Serial.print(ch + 1);
        Serial.print("] Gear UP: ");
        Serial.print(GEAR_NAME[prevGear]);
        Serial.print(" → ");
        Serial.println(GEAR_NAME[currentGear[ch]]);
        delay(SETTLE_MS);
        changed = true;

      } else {
        // Already at Gear 3, still too low
        // Sensor may be short circuit or resistance below ~5Ω
        Serial.print("[CH"); Serial.print(ch + 1);
        Serial.println("] WARNING: Gear 3 max, reading still too low");
        Serial.print("[CH"); Serial.print(ch + 1);
        Serial.println("]          Possible short circuit or sensor < 5 Ohm");
        lowCount[ch] = 0;
      }
    }
  }

  // --- Reading too HIGH → need less current → go DOWN one gear ---
  else if (adc > ADC_TOO_HIGH) {
    highCount[ch]++;
    lowCount[ch]        = 0;
    disconnectCount[ch] = 0;

    if (highCount[ch] >= HYST_DOWN) {
      highCount[ch] = 0;

      if (currentGear[ch] > 0) {
        // Go down one gear
        int prevGear = currentGear[ch];
        setGear(ch, currentGear[ch] - 1);
        Serial.print("[CH"); Serial.print(ch + 1);
        Serial.print("] Gear DOWN: ");
        Serial.print(GEAR_NAME[prevGear]);
        Serial.print(" → ");
        Serial.println(GEAR_NAME[currentGear[ch]]);
        delay(SETTLE_MS);
        changed = true;

      } else {
        // Already at Gear 1, still too high → disconnected
        disconnectCount[ch]++;
        if (disconnectCount[ch] >= DISCONNECT_READS) {
          if (isConnected[ch]) {
            Serial.print("[CH"); Serial.print(ch + 1);
            Serial.println("] Sensor disconnected");
          }
          isConnected[ch]      = false;
          disconnectCount[ch]  = 0;
        }
      }
    }
  }

  // --- Reading in valid range ---
  else {
    // Valid reading — reset all counters
    lowCount[ch]        = 0;
    highCount[ch]       = 0;
    disconnectCount[ch] = 0;

    // If was previously disconnected → announce reconnection
    if (!isConnected[ch]) {
      Serial.print("[CH"); Serial.print(ch + 1);
      Serial.println("] Sensor connected — initialising...");
      // Reset to Gear 1 for fresh auto-range
      setGear(ch, 0);
      delay(SETTLE_MS);
      changed = true;
    }
    isConnected[ch] = true;
  }

  return changed;
}

// ============================================================
// FUNCTION: Process one channel completely
// Read → auto-range → calculate → print
// ============================================================
void processChannel(int ch) {

  // If gear just changed, give extra settle time
  if (gearJustChanged[ch]) {
    delay(SETTLE_MS);
    gearJustChanged[ch] = false;
  }

  // Read ADC
  int adc = readADC(ch);

  // Auto range — may switch gear
  bool changed = autoRange(ch, adc);

  // If gear changed, re-read after settling
  if (changed) {
    delay(SETTLE_MS);
    adc = readADC(ch);
    // Run auto-range again on new reading
    // (handles case where new gear also out of range)
    changed = autoRange(ch, adc);
    if (changed) {
      delay(SETTLE_MS);
      adc = readADC(ch);
    }
  }

  // Calculate resistance
  float r = calcResistance(adc, currentGear[ch]);
  if (r > 0) lastResistance[ch] = r;

  // --- Print channel result ---
  Serial.print("CH"); Serial.print(ch + 1);
  Serial.print(" [");
  Serial.print(GEAR_NAME[currentGear[ch]]);
  Serial.print("] ADC:");
  // Pad ADC for alignment
  if (adc < 1000) Serial.print(" ");
  if (adc < 100)  Serial.print(" ");
  if (adc < 10)   Serial.print(" ");
  Serial.print(adc);
  Serial.print(" V:");
  float voltage = (adc / (float)ADC_MAX) * VREF;
  Serial.print(voltage, 4);
  Serial.print(" | ");

  if (!isConnected[ch]) {
    Serial.println("NOT CONNECTED");
  } else {
    Serial.print("R: ");
    Serial.println(formatR(r));
  }
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(9600);

  // Print startup banner
  Serial.println();
  Serial.println("============================================");
  Serial.println("  Gas Sensor Readout Board  v3.0          ");
  Serial.println("  3-Channel Howland Current Pump           ");
  Serial.println("  Auto-Ranging | Disconnect Detection      ");
  Serial.println("============================================");
  Serial.print  ("  VIN        : "); Serial.print(VIN, 3);   Serial.println(" V");
  Serial.print  ("  Ron comp   : "); Serial.print(RON, 0);   Serial.println(" Ohm");
  Serial.print  ("  ADC ref    : "); Serial.print(VREF, 1);  Serial.println(" V");
  Serial.print  ("  Avg samples: "); Serial.println(AVG_SAMPLES);
  Serial.println("--------------------------------------------");
  Serial.println("  Gear 1: 1MOhm  Rsense | Range: 100kΩ–10MΩ");
  Serial.println("  Gear 2: 10kOhm Rsense | Range:  1kΩ–100kΩ");
  Serial.println("  Gear 3: 100Ohm Rsense | Range:  5Ω–1kΩ  ");
  Serial.println("============================================");

  // Set all gear pins as output and LOW — safe start
  for (int ch = 0; ch < NUM_CH; ch++) {
    for (int g = 0; g < 3; g++) {
      pinMode(GEAR_PINS[ch][g], OUTPUT);
      digitalWrite(GEAR_PINS[ch][g], LOW);
    }
  }

  // Wait for power supply and op-amps to fully stabilise
  Serial.println("Waiting for supply to stabilise...");
  delay(STARTUP_DELAY);

  // Start all channels at Gear 1 — safest, lowest current
  for (int ch = 0; ch < NUM_CH; ch++) {
    setGear(ch, 0);
    delay(SETTLE_MS);
  }

  Serial.println("All channels initialised at Gear 1.");
  Serial.println("Scanning for connected sensors...");
  Serial.println("--------------------------------------------");

  // Initial scan to detect connected sensors
  // Run a few readings to let auto-range settle
  for (int scan = 0; scan < 8; scan++) {
    for (int ch = 0; ch < NUM_CH; ch++) {
      int adc = readADC(ch);
      autoRange(ch, adc);
    }
    delay(100);
  }

  Serial.println("Ready.");
  Serial.println("============================================");
  Serial.println();
}

// ============================================================
// MAIN LOOP
// ============================================================
void loop() {

  // Print separator with timestamp
  Serial.print("t=");
  Serial.print(millis() / 1000);
  Serial.println("s ----------------------------------------");

  // Process all three channels
  for (int ch = 0; ch < NUM_CH; ch++) {
    processChannel(ch);
  }

  Serial.println();

  // Wait before next reading cycle
  delay(LOOP_DELAY_MS);
}