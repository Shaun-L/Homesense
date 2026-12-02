# Bill of materials

One HomeSense unit, as built on a breadboard from the CS244P kit. Prices are typical single-unit online prices and rough volume estimates (1,000 units), in USD.

| # | Part | Qty | Used for | Unit price (1 pc) | Est. at 1,000 pcs |
|---|---|---|---|---|---|
| 1 | ESP32 DevKit V1 (ESP-WROOM-32), 30-pin | 1 | Microcontroller, Wi-Fi | $6.00 | $3.00 (bare module) |
| 2 | BMP280 breakout, I2C (address 0x76) | 1 | Indoor temperature and pressure | $2.00 | $1.00 |
| 3 | SSD1306 OLED, 0.96" 128×64, SPI | 1 | Emotion face and readings | $4.00 | $2.50 |
| 4 | 10 kΩ rotary potentiometer | 1 | Target temperature knob | $0.50 | $0.20 |
| 5 | Tactile push button | 2 | Snooze, change screen | $0.10 | $0.05 |
| 6 | Passive buzzer | 1 | Audible alert | $0.50 | $0.20 |
| 7 | 5 mm LED: red, yellow, green | 3 | Hot / warning / comfortable | $0.05 | $0.02 |
| 8 | 220–330 Ω resistor | 3 | LED current limiting | $0.02 | $0.01 |
| 9 | Breadboard and jumper wires | 1 set | Prototype wiring (a PCB at volume) | $5.00 | $1.50 (PCB) |
| 10 | Micro-USB cable and 5 V USB power adapter | 1 | Power | $5.00 | $2.00 |
| 11 | Enclosure | 1 | Not used in the prototype | — | $1.50 |

**Prototype total:** about $24. **Estimated at 1,000 units:** about $12.50 per device.

Parts in the kit that HomeSense does not use: MPU-6050 (0x68), ATECC608A (0x60, planned for hardware signing, see [ADR 0004](adr/0004-hmac-message-signing.md)), servo.

## Wiring

| Part | ESP32 pin |
|---|---|
| BMP280 SDA / SCL | GPIO 21 / GPIO 22 (3.3 V, GND) |
| OLED CS / DC / RST | GPIO 5 / GPIO 16 / GPIO 17 |
| OLED SCK / MOSI | GPIO 18 / GPIO 23 |
| LED red / yellow / green (through resistors) | GPIO 2 / GPIO 4 / GPIO 15 |
| Button 1 / Button 2 (to GND, internal pull-up) | GPIO 32 / GPIO 33 |
| Potentiometer wiper (ends to 3.3 V and GND) | GPIO 34 |
| Buzzer | GPIO 27 |

Software dependencies are pinned in `platformio.ini` (firmware) and `server/package-lock.json` (server).
