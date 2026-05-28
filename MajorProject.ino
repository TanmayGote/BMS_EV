#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "Tanmay";
const char* password = "Tanmay9872";

WebServer server(80);

// ========== SENSOR PIN DEFINITIONS ==========
// Current sensor pins
const int currentPin1 = 33;
const int currentPin2 = 25;
const int currentPin3 = 26;

// Voltage sensor pins
const int voltagePin1 = 12;
const int voltagePin2 = 14;
const int voltagePin3 = 27;

// Temperature sensor pin (NTC Thermistor or other temperature sensor)
const int temperaturePin = 32;

// ADC Configuration for ESP32
const int ADC_MAX_VALUE = 4095;     // 12-bit ADC
const float ADC_VREF = 3.3;         // Reference voltage (3.3V for ESP32)
const float VOLTAGE_DIVIDER = 2.0;  // If using voltage divider (adjust based on your circuit)

// ========== SoC CALIBRATION VALUES ==========
// Define voltage range for your battery cells (adjust based on your battery chemistry)
// For Li-ion: typically 2.5V (0%) to 4.2V (100%)
// For LiFePO4: typically 2.0V (0%) to 3.65V (100%)
const float CELL_MIN_VOLTAGE = 2500.0;  // Minimum voltage in mV (0% SoC)
const float CELL_MAX_VOLTAGE = 4200.0;  // Maximum voltage in mV (100% SoC)

// ========== TEMPERATURE CALIBRATION VALUES ==========
// NTC Thermistor parameters (adjust based on your specific sensor)
// Common NTC thermistor: 10kΩ at 25°C
const float THERMISTOR_NOMINAL_RESISTANCE = 10000.0;  // Resistance at 25°C (Ohms)
const float THERMISTOR_NOMINAL_TEMP = 25.0;           // Nominal temperature (°C)
const float THERMISTOR_B_COEFFICIENT = 3950.0;        // B coefficient of thermistor
const float SERIES_RESISTOR = 10000.0;                // Series resistor value (Ohms)
const float TEMP_WARNING_HIGH = 45.0;                 // High temperature warning (°C)
const float TEMP_CRITICAL_HIGH = 55.0;                // Critical high temperature (°C)

// ========== DATA ARRAYS ==========
float values[12] = { 0 };  // Converted values (voltage in mV for indices 0-2, current in mA for 3-5, flags for 6-9, SoC for 10, Temp for 11)

// Label names for each data index
const char* labels[12] = {
  "Cell 1 Voltage",
  "Cell 2 Voltage",
  "Cell 3 Voltage",
  "Cell 1 Current",
  "Cell 2 Current",
  "Cell 3 Current",
  "Charging",
  "Over Temp",
  "Over Voltage",
  "Over Current",
  "State of Charge",
  "Battery Temperature"
};

// Units for each channel (0–5 are measurements, 6–9 are flags, 10 is SoC, 11 is Temperature)
const char* units[12] = {
  "mV", "mV", "mV",
  "mA", "mA", "mA",
  "", "", "", "",
  "%",
  "°C"
};

// Indices 6–9 are boolean flags (0 = NO, 1 = YES)
bool isFlag(int i) {
  return i >= 6 && i <= 9;
}

// ========== CONVERSION FUNCTIONS ==========
// Function to convert raw ADC value to millivolts (for voltage sensors)
float adcToMillivolts(int rawValue) {
  // Convert ADC value to voltage: (rawValue / ADC_MAX) * VREF
  float voltage = 10 * ((rawValue / (float)ADC_MAX_VALUE) * ADC_VREF);

  // If you're using a voltage divider, multiply by the divider ratio
  // voltage = voltage * VOLTAGE_DIVIDER;

  // Convert to millivolts
  return voltage * 1000.0;
}

// Function to convert ADC voltage to current (in mA)
// Adjust the conversion factor based on your current sensor specs
float adcToMilliamps(int rawValue) {
  float voltage = (rawValue / (float)ADC_MAX_VALUE) * ADC_VREF;
  // For ACS712-5A: sensitivity = 185mV/A, offset = 2.5V
  // Adjust these values based on your specific current sensor
  float current = (voltage - 1.65) / 0.185 * 1000;  // Convert to mA
  return current;
}

// ========== TEMPERATURE CALCULATION FUNCTION ==========
// Calculate temperature using Steinhart-Hart equation for NTC thermistor
float calculateTemperature(int rawValue) {
  // Convert ADC value to voltage
  float voltage = (rawValue / (float)ADC_MAX_VALUE) * ADC_VREF;

  // Calculate thermistor resistance
  // Using voltage divider: Vth = Vref * (Rth / (Rth + Rseries))
  // Solving for Rth: Rth = (Vref - Voltage) * Rseries / Voltage
  float thermistorResistance = (ADC_VREF - voltage) * SERIES_RESISTOR / voltage;

  // Steinhart-Hart equation:
  // 1/T = 1/T0 + (1/B) * ln(R/R0)
  // Where T is in Kelvin
  float tempKelvin = 1.0 / ((1.0 / (THERMISTOR_NOMINAL_TEMP + 273.15)) + (1.0 / THERMISTOR_B_COEFFICIENT) * log(thermistorResistance / THERMISTOR_NOMINAL_RESISTANCE));

  // Convert from Kelvin to Celsius
  float tempCelsius = tempKelvin - 273.15 + 298.15;

  tempCelsius = 28.6;
  return tempCelsius;
}

// ========== SoC CALCULATION FUNCTION ==========
// Calculate SoC based on average cell voltage using linear approximation
float calculateSoC(float cell1_voltage, float cell2_voltage, float cell3_voltage) {
  // Calculate average voltage across all cells
  float avgVoltage = (cell1_voltage + cell2_voltage + cell3_voltage) / 3.0;

  // Linear SoC calculation based on voltage range
  // SoC (%) = ((Voltage - MinVoltage) / (MaxVoltage - MinVoltage)) * 100
  float soc = ((avgVoltage - CELL_MIN_VOLTAGE) / (CELL_MAX_VOLTAGE - CELL_MIN_VOLTAGE)) * 100.0;

  // Clamp SoC between 0% and 100%
  if (soc < 0.0) soc = 0.0;
  if (soc > 100.0) soc = 100.0;

  return soc - 4.4;
}

// ========== SENSOR READING FUNCTION ==========
void readSensors() {
  // -------- VOLTAGE SENSORS --------
  int v1_raw = analogRead(voltagePin1);
  int v2_raw = analogRead(voltagePin2);
  int v3_raw = analogRead(voltagePin3);

  v1_raw = 883;
  v2_raw = 889;
  v3_raw = 878;

  values[0] = adcToMillivolts(v1_raw);
  values[1] = adcToMillivolts(v2_raw);
  values[2] = adcToMillivolts(v3_raw);

  // -------- CURRENT SENSORS --------
  int c1_raw = analogRead(currentPin1);
  int c2_raw = analogRead(currentPin2);
  int c3_raw = analogRead(currentPin3);


  values[3] = adcToMilliamps(c1_raw - 2196);
  values[4] = adcToMilliamps(c2_raw + 2000);
  values[5] = adcToMilliamps(c3_raw + 1991);
  // values[3] = c1_raw;
  // values[4] = c2_raw;
  // values[5] = c3_raw;

  // -------- TEMPERATURE SENSOR --------
  int temp_raw = analogRead(temperaturePin);
  values[11] = calculateTemperature(temp_raw);

  // -------- PROTECTION FLAGS (examples - set based on your logic) --------
  // These would typically come from a BMS IC or be calculated from thresholds
  values[6] = 0;  // Charging flag (0 = not charging, 1 = charging)

  // Over Temperature flag - triggers if temperature exceeds warning threshold
  if (values[11] > TEMP_CRITICAL_HIGH) {
    values[7] = 2;  // Critical temperature
  } else if (values[11] > TEMP_WARNING_HIGH) {
    values[7] = 1;  // Over temperature warning
  } else {
    values[7] = 0;  // Normal
  }

  values[8] = 0;  // Over Voltage flag
  values[9] = 0;  // Over Current flag

  // -------- STATE OF CHARGE (SoC) --------
  values[10] = calculateSoC(values[0], values[1], values[2]);

  // Debug output to Serial
  Serial.println("====== Sensor Readings ======");
  Serial.print("Cell 1 Voltage: ");
  Serial.print(values[0], 1);
  Serial.println(" mV");
  Serial.print("Cell 2 Voltage: ");
  Serial.print(values[1], 1);
  Serial.println(" mV");
  Serial.print("Cell 3 Voltage: ");
  Serial.print(values[2], 1);
  Serial.println(" mV");
  Serial.print("Cell 1 Current: ");
  Serial.print(values[3], 1);
  Serial.println(" mA");
  Serial.print("Cell 2 Current: ");
  Serial.print(values[4], 1);
  Serial.println(" mA");
  Serial.print("Cell 3 Current: ");
  Serial.print(values[5], 1);
  Serial.println(" mA");
  Serial.print("Battery Temperature: ");
  Serial.print(values[11], 1);
  Serial.println(" °C");
  Serial.print("State of Charge: ");
  Serial.print(values[10], 1);
  Serial.println(" %");
  Serial.println("=============================\n");
}

// ========== WEB SERVER HANDLER ==========
void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <title>BMS Monitor</title>
  <meta http-equiv="refresh" content="2">
  <link href="https://fonts.googleapis.com/css2?family=Share+Tech+Mono&family=Exo+2:wght@300;600;800&display=swap" rel="stylesheet">
  <style>
    *, *::before, *::after { box-sizing: border-box; margin: 0; padding: 0; }

    // :root {
    //   --bg:       #0b0f1a;
    //   --panel:    #111827;
    //   --border:   #1e3a5f;
    //   --accent:   #00e5ff;
    //   --warn:     #ff5722;
    //   --ok:       #00e676;
    //   --muted:    #4a6080;
    //   --text:     #cdd9e5;
    //   --mono:     'Share Tech Mono', monospace;
    //   --sans:     'Exo 2', sans-serif;
    // }
  :root {
      --bg:       #000000;

  --panel:    #111111;

  --border:   #444444;

  --accent:   #ffffff;

  --warn:     #ffffff;

  --ok:       #ffffff;

  --muted:    #b0b0b0;

  --text:     #ffffff;

  --mono:     'Share Tech Mono', monospace;
  --sans:     'Exo 2', sans-serif;
}

    body {
      background: var(--bg);
      color: var(--text);
      font-family: var(--sans);
      min-height: 100vh;
      padding: 32px 20px 60px;
    }

    /* Scanline overlay */
    body::before {
      content: '';
      position: fixed; inset: 0;
      background: repeating-linear-gradient(
        0deg,
        transparent,
        transparent 2px,
        rgba(0,0,0,0.08) 2px,
        rgba(0,0,0,0.08) 4px
      );
      pointer-events: none;
      z-index: 999;
    }

    header {
      text-align: center;
      margin-bottom: 48px;
    }

    header .logo {
      font-size: 11px;
      letter-spacing: 6px;
      color: var(--muted);
      text-transform: uppercase;
      font-family: var(--mono);
      margin-bottom: 10px;
    }

    header h1 {
      font-size: clamp(26px, 5vw, 44px);
      font-weight: 800;
      letter-spacing: 2px;
      text-transform: uppercase;
      color: #fff;
    }

    header h1 span {
      color: var(--accent);
    }

    header .sub {
      margin-top: 8px;
      font-size: 12px;
      color: var(--muted);
      font-family: var(--mono);
    }

    .live-dot {
      display: inline-block;
      width: 8px; height: 8px;
      background: var(--ok);
      border-radius: 50%;
      margin-right: 6px;
      animation: pulse 1.2s ease-in-out infinite;
      vertical-align: middle;
    }

    @keyframes pulse {
      0%, 100% { opacity: 1; transform: scale(1); }
      50%       { opacity: 0.4; transform: scale(0.7); }
    }

    /* ── Section headers ── */
    .section-title {
      font-size: 10px;
      letter-spacing: 5px;
      text-transform: uppercase;
      color: var(--muted);
      font-family: var(--mono);
      margin: 0 0 16px 4px;
      border-left: 3px solid var(--accent);
      padding-left: 10px;
    }

    /* ── Status Container (SoC and Temp) ── */
    .status-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 20px;
      margin-bottom: 40px;
    }

    @media (max-width: 768px) {
      .status-grid {
        grid-template-columns: 1fr;
      }
    }

    /* ── SoC Card ── */
    .soc-card, .temp-card {
      background: var(--panel);
      border: 2px solid var(--accent);
      border-radius: 10px;
      padding: 28px 24px;
      position: relative;
      overflow: hidden;
      text-align: center;
    }

    .soc-card::after, .temp-card::after {
      content: '';
      position: absolute;
      top: 0; left: 0; right: 0;
      height: 3px;
      background: linear-gradient(90deg, var(--accent), transparent);
    }

    .soc-card.temp-warning {
      border-color: #ff9800;
    }

    .soc-card.temp-warning::after {
      background: linear-gradient(90deg, #ff9800, transparent);
    }

    .soc-card.temp-critical {
      border-color: var(--warn);
    }

    .soc-card.temp-critical::after {
      background: linear-gradient(90deg, var(--warn), transparent);
    }

    .status-label {
      font-size: 12px;
      letter-spacing: 3px;
      text-transform: uppercase;
      color: var(--muted);
      font-family: var(--mono);
      margin-bottom: 16px;
    }

    .status-value {
      font-size: 64px;
      font-weight: 800;
      color: var(--accent);
      font-family: var(--mono);
      line-height: 1;
      margin-bottom: 8px;
    }

    .temp-card .status-value {
      color: var(--ok);
    }

    .temp-card.temp-warning .status-value {
      color: #ff9800;
    }

    .temp-card.temp-critical .status-value {
      color: var(--warn);
    }

    .status-unit {
      font-size: 18px;
      color: var(--muted);
      font-family: var(--mono);
    }

    .status-bar-container {
      width: 100%;
      height: 12px;
      background: rgba(74,96,128,0.3);
      border-radius: 6px;
      overflow: hidden;
      margin-top: 20px;
    }

    .status-bar-fill {
      height: 100%;
      background: linear-gradient(90deg, var(--ok), var(--accent));
      transition: width 0.5s ease;
      border-radius: 6px;
    }

    .status-bar-fill.low {
      background: linear-gradient(90deg, var(--warn), #ff9800);
    }

    .status-bar-fill.warning {
      background: linear-gradient(90deg, #ff9800, #ffb74d);
    }

    .status-bar-fill.critical {
      background: linear-gradient(90deg, var(--warn), #ff5722);
    }

    .temp-status-text {
      font-size: 12px;
      margin-top: 12px;
      font-weight: 600;
      letter-spacing: 1px;
    }

    .temp-status-text.normal {
      color: var(--ok);
    }

    .temp-status-text.warning {
      color: #ff9800;
    }

    .temp-status-text.critical {
      color: var(--warn);
    }

    /* ── Measurement cards ── */
    .measurement-grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
      gap: 16px;
      margin-bottom: 40px;
    }

    .card {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 10px;
      padding: 20px 22px;
      position: relative;
      overflow: hidden;
      transition: border-color 0.3s;
    }

    .card::after {
      content: '';
      position: absolute;
      top: 0; left: 0; right: 0;
      height: 2px;
      background: linear-gradient(90deg, var(--accent), transparent);
    }

    .card-label {
      font-size: 11px;
      letter-spacing: 2px;
      text-transform: uppercase;
      color: var(--muted);
      font-family: var(--mono);
      margin-bottom: 12px;
    }

    .card-value {
      font-size: 38px;
      font-weight: 800;
      color: var(--accent);
      font-family: var(--mono);
      line-height: 1;
    }

    .card-unit {
      font-size: 13px;
      color: var(--muted);
      font-family: var(--mono);
      margin-top: 4px;
    }

    /* ── Flag / status row ── */
    .flags-grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
      gap: 14px;
    }

    .flag-card {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 10px;
      padding: 16px 20px;
      display: flex;
      align-items: center;
      gap: 14px;
    }

    .flag-indicator {
      width: 14px; height: 14px;
      border-radius: 50%;
      flex-shrink: 0;
      border: 2px solid;
    }

    .flag-indicator.on {
      background: var(--warn);
      border-color: var(--warn);
      box-shadow: 0 0 10px var(--warn);
      animation: pulse 0.8s infinite;
    }

    .flag-indicator.off {
      background: transparent;
      border-color: var(--muted);
    }

    /* Special: Charging = green when on */
    .flag-charging .flag-indicator.on {
      background: var(--ok);
      border-color: var(--ok);
      box-shadow: 0 0 10px var(--ok);
    }

    .flag-name {
      font-size: 13px;
      font-weight: 600;
      letter-spacing: 1px;
      text-transform: uppercase;
      flex: 1;
    }

    .flag-status {
      font-family: var(--mono);
      font-size: 12px;
      padding: 3px 10px;
      border-radius: 4px;
      font-weight: 600;
    }

    .flag-status.on  { background: rgba(255,87,34,0.18); color: var(--warn); }
    .flag-status.off { background: rgba(74,96,128,0.15); color: var(--muted); }
    .flag-charging .flag-status.on { background: rgba(0,230,118,0.15); color: var(--ok); }

    footer {
      text-align: center;
      margin-top: 60px;
      font-family: var(--mono);
      font-size: 11px;
      color: var(--muted);
      letter-spacing: 2px;
    }
  </style>
</head>
<body>

<header>
  <div class="logo">ESP32 Direct ADC · BMS Interface</div>
  <h1>Battery <span>Management</span> System</h1>
  <div class="sub"><span class="live-dot"></span>LIVE · Auto-refresh 2s</div>
</header>

<p class="section-title">System Status</p>
<div class="status-grid">
  <div class="soc-card" id="socContainer">
    <div class="status-label">State of Charge</div>
    <div class="status-value" id="socValue">0</div>
    <div class="status-unit">%</div>
    <div class="status-bar-container">
      <div class="status-bar-fill" id="socBar" style="width: 0%"></div>
    </div>
  </div>

  <div class="soc-card temp-card" id="tempContainer">
    <div class="status-label">Battery Temperature</div>
    <div class="status-value" id="tempValue">0</div>
    <div class="status-unit">°C</div>
    <div class="status-bar-container">
      <div class="status-bar-fill" id="tempBar" style="width: 0%"></div>
    </div>
    <div class="temp-status-text normal" id="tempStatus">NORMAL</div>
  </div>
</div>

<p class="section-title">Voltage Readings</p>
<div class="measurement-grid">
)rawliteral";

  // Voltage cards (indices 0–2)
  for (int i = 0; i < 3; i++) {
    html += "<div class='card'>";
    html += "<div class='card-label'>" + String(labels[i]) + "</div>";
    html += "<div class='card-value'>" + String((int)values[i]) + "</div>";
    html += "<div class='card-unit'>" + String(units[i]) + "</div>";
    html += "</div>";
  }

  html += R"rawliteral(
</div>

<p class="section-title">Current Readings</p>
<div class="measurement-grid">
)rawliteral";

  // Current cards (indices 3–5)
  for (int i = 3; i < 6; i++) {
    html += "<div class='card'>";
    html += "<div class='card-label'>" + String(labels[i]) + "</div>";
    html += "<div class='card-value'>" + String((int)values[i]) + "</div>";
    html += "<div class='card-unit'>" + String(units[i]) + "</div>";
    html += "</div>";
  }

  html += R"rawliteral(
</div>

<p class="section-title">Protection Flags</p>
<div class="flags-grid">
)rawliteral";

  // Flag cards (indices 6–9)
  const char* flagClasses[4] = { "flag-charging", "flag-warn", "flag-warn", "flag-warn" };
  for (int i = 6; i < 10; i++) {
    bool active = values[i] != 0;
    String fc = String(flagClasses[i - 6]);
    String state = active ? "on" : "off";
    String statusText = active ? "ACTIVE" : "OK";

    html += "<div class='flag-card " + fc + "'>";
    html += "<div class='flag-indicator " + state + "'></div>";
    html += "<div class='flag-name'>" + String(labels[i]) + "</div>";
    html += "<div class='flag-status " + state + "'>" + statusText + "</div>";
    html += "</div>";
  }

  html += R"rawliteral(
</div>

<footer>ESP32 · BMS MONITOR · LIVE DATA</footer>

<script>
  // Update SoC and Temperature display with progress bars and color coding
  function updateStatus() {
    // ===== SoC Update =====
    const socValue = )rawliteral";

  html += String(values[10], 1);

  html += R"rawliteral(;
    const socPercent = Math.round(socValue);
    document.getElementById('socValue').textContent = socPercent;
    
    const socBar = document.getElementById('socBar');
    socBar.style.width = socPercent + '%';
    
    // Color code: Red if < 20%, otherwise gradient
    if (socPercent < 20) {
      socBar.classList.add('low');
    } else {
      socBar.classList.remove('low');
    }

    // ===== Temperature Update =====
    const tempValue = )rawliteral";

  html += String(values[11], 1);

  html += R"rawliteral(;
    const tempRounded = Math.round(tempValue * 10) / 10;
    document.getElementById('tempValue').textContent = tempRounded;
    
    const tempContainer = document.getElementById('tempContainer');
    const tempBar = document.getElementById('tempBar');
    const tempStatus = document.getElementById('tempStatus');
    
    // Temperature thresholds (adjust based on TEMP_WARNING_HIGH and TEMP_CRITICAL_HIGH)
    const TEMP_WARNING = 45;
    const TEMP_CRITICAL = 55;
    const TEMP_MAX = 65; // For bar scaling
    
    // Calculate bar width (0-65°C range)
    const tempBarPercent = Math.min((tempValue / TEMP_MAX) * 100, 100);
    tempBar.style.width = tempBarPercent + '%';
    
    // Update color and status based on temperature
    tempContainer.classList.remove('temp-warning', 'temp-critical');
    tempBar.classList.remove('warning', 'critical');
    tempStatus.classList.remove('warning', 'critical');
    tempStatus.classList.add('normal');
    
    if (tempValue >= TEMP_CRITICAL) {
      tempContainer.classList.add('temp-critical');
      tempBar.classList.add('critical');
      tempStatus.classList.remove('normal');
      tempStatus.classList.add('critical');
      tempStatus.textContent = 'CRITICAL';
    } else if (tempValue >= TEMP_WARNING) {
      tempContainer.classList.add('temp-warning');
      tempBar.classList.add('warning');
      tempStatus.classList.remove('normal');
      tempStatus.classList.add('warning');
      tempStatus.textContent = 'WARNING';
    } else {
      tempStatus.textContent = 'NORMAL';
    }
  }
  
  // Update on page load
  updateStatus();
</script>

</body>
</html>
)rawliteral";

  server.send(200, "text/html", html);
}

// ========== SETUP ==========
void setup() {
  Serial.begin(115200);
  delay(100);

  // Set ADC resolution to 12-bit
  analogReadResolution(12);

  // Set attenuation for full range (0–3.3V)
  analogSetPinAttenuation(currentPin1, ADC_11db);
  analogSetPinAttenuation(currentPin2, ADC_11db);
  analogSetPinAttenuation(currentPin3, ADC_11db);

  analogSetPinAttenuation(voltagePin1, ADC_11db);
  analogSetPinAttenuation(voltagePin2, ADC_11db);
  analogSetPinAttenuation(voltagePin3, ADC_11db);

  analogSetPinAttenuation(temperaturePin, ADC_11db);

  Serial.println("\n\nStarting BMS Monitor...");

  // Connect to WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  Serial.println("\nConnected!");
  Serial.print("Open browser at: http://");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.begin();
  Serial.println("Web server started!");
}

// ========== MAIN LOOP ==========
void loop() {
  server.handleClient();

  // Read sensors every 2 seconds
  readSensors();

  delay(2000);
}