# gas-sensor-readoutboard
Designed and fabricated a PCB based analog front-end readout board using a Improved Howland current pump topology with op-amp current-sensing and voltage-buffer stages for resistive gas sensors, supporting a 100 Ω–10 MΩ dynamic range for real-time environmental monitoring
# Gas Sensor Resistance Readout Board

**3-Channel Improved Howland Current Pump | Auto-Ranging | Live Data Acquisition**

A portable, three-channel resistance readout board designed for real-time characterisation of gas sensor resistance. Built around the Improved Howland Current Pump topology with automatic gear-switching across a range of **5 Ω to 10.5 MΩ**.

---

## Quick Start

### Hardware required
- Fabricated PCB (Gerbers in `hardware/gerbers/`)
- 2× TL074CN or TL084CN (DIP-14)
- 3× CD4066BE (DIP-14)
- Components per BOM (`hardware/BOM.csv`)
- 9 V PP3 battery
- DD0315NA negative buck converter module
- Arduino Uno
- Laptop with USB

### Firmware
1. Open `firmware/gas_sensor_readout/gas_sensor_readout.ino` in Arduino IDE
2. **Measure actual VIN** at the VIN node on your board with a multimeter and update:
   ```cpp
   const float VIN = 0.443;  // update to your measured value
   ```
3. Upload to Arduino Uno
4. Open Serial Monitor at **9600 baud** to verify readings

### Python Dashboard
```bash
pip install pyserial matplotlib numpy
python software/dashboard.py          # auto-detect Arduino port
python software/dashboard.py --port COM3   # Windows — specify port
```

**Controls:** `S` = Save CSV | `C` = Clear plot | `Q` = Quit

---

## System Architecture

```
9V Battery ──┬──── +9V ──────────────────► TL074 V+
             └──── DD0315NA module ──────► -12V ──► TL074 V-

Laptop USB ──► Arduino Uno ──► +5V ──────► CD4066BE VDD
                          └──► 5V divider ► VIN ≈ 0.443V ► Howland pump input

3× Sensor ──► S1/S2/S3 headers ──► Howland pump ──► SENSOR_TOP ──► Arduino ADC
```

---

## Measurement Ranges

| Gear | Rsense | Injected current | Sensor range |
|------|--------|-----------------|--------------|
| 1 | 1 MΩ | 0.443 µA | 100 kΩ → 10.5 MΩ |
| 2 | 10 kΩ | 44.3 µA | 1 kΩ → 100 kΩ |
| 3 | 100 Ω | 4.43 mA | 5 Ω → 1 kΩ |

Auto-ranging switches gears automatically with hysteresis. All three channels are independent.

---

## Arduino Pin Assignment

| Signal | Arduino | Signal | Arduino |
|--------|---------|--------|---------|
| CH1_G1 | D8 | CH3_G1 | D2 |
| CH1_G2 | D9 | CH3_G2 | D3 |
| CH1_G3 | D10 | CH3_G3 | D4 |
| CH2_G1 | D5 | ADC CH1 | A0 |
| CH2_G2 | D6 | ADC CH2 | A1 |
| CH2_G3 | D7 | ADC CH3 | A2 |
| +5V | 5V pin | GND | GND pin |

---

## Repository Structure

```
gas-sensor-readout-board/
├── README.md
├── docs/
│   ├── Gas_Sensor_Readout_Board_Report.docx
│   └── images/
├── hardware/
│   ├── kicad/              ← KiCad 9.0 project files
│   ├── gerbers/            ← Fabrication-ready Gerbers
│   └── BOM.csv
├── firmware/
│   └── gas_sensor_readout/
│       └── gas_sensor_readout.ino
├── software/
│   ├── dashboard.py
│   └── requirements.txt
└── calibration/
    └── calibration_values.md
```

---

## PCB Fabrication Specs

| Spec | Value |
|------|-------|
| Layers | 2 |
| Copper weight | 1 oz |
| Surface finish | HASL or ENIG |
| Min track width | 0.25 mm |
| Min clearance | 0.2 mm |

Send `hardware/gerbers/gerbers.zip` to any standard PCB manufacturer.

---

## Calibration

Before first use, measure with a multimeter and update these constants in the firmware:

```cpp
const float VIN  = 0.443;  // Measure at R_VIN1/R_VIN2 junction
const float VREF = 5.0;    // Measure Arduino 5V pin to GND
const float RON  = 80.0;   // CD4066BE switch on-resistance
```

See `calibration/calibration_values.md` for full procedure.

---

## Known Limitations

- Absolute accuracy ±10% at Gear 1 high end (Howland resistor mismatch). Use matched resistors for better accuracy.
- Buck module (DD0315NA) current rating unspecified — avoid running all 3 channels in Gear 3 simultaneously.
- 10-bit ADC (Arduino Uno) gives 4.88 mV/LSB resolution.

---

*Designed with KiCad 9.0 | Firmware: Arduino C++ | Dashboard: Python 3 + matplotlib*
