# JK BMS BLE Protocol Documentation

## BLE Service & Characteristic

The BMS is accessible via the following BLE service:
- Service UUID: `0xFFE0`
- Write Characteristic UUID: `0xFFE1` (handle `0x03`) - Used to send commands
- Notification Characteristic UUID: `0xFFE1` (handle `0x05`) - Used to receive notifications

**Note:** While both characteristics share the same UUID (`0xFFE1`), they have different handles and purposes:
- Commands are written to handle `0x03`
- Notifications are received on handle `0x05`

## Communication Flow

1. Establish BLE connection
2. Register for notifications on characteristic `0xFFE1` (handle `0x05`)
3. Send `0x96` on characteristic `0xFFE1` (handle `0x03`) → BMS responds with Frame 0x01 (settings)
4. Send `0x97` on characteristic `0xFFE1` (handle `0x03`) → BMS responds with Frame 0x03 (device info)
5. After both commands are acknowledged, BMS automatically streams Frame 0x02 (cell info) periodically

## Command Structure

Commands are sent as 20-byte frames with the following format:

| Offset | Length | Description |
|-------:|-------:|-------------|
|    0-3 |      4 | Header (0xAA 0x55 0x90 0xEB) |
|      4 |      1 | Command byte |
|      5 |      1 | Length byte |
|   6-15 |     10 | Data (command-specific payload) |
|     16 |      1 | Counter (sequence counter, wraps at 0xFF) |
|  17-18 |      2 | Reserved (0x00 0x00) |
|     19 |      1 | CRC |

Text registers use bytes 6-18 for the text (at most 13 bytes) and the length byte for its length; the JK app 6.3
sends them that way.

### Command Types

- `0x97`: Device info request → triggers Frame 0x03 (device info)
- `0x96`: Settings request → triggers Frame 0x01 (settings); Frame 0x02 (cell data) auto-streams once both `0x96` and `0x97` have been sent
- `0x9B`: Sets the device name (device info bytes 46-61, 1-13 characters `A-Z a-z 0-9 _ -`), which is also the name
  the BMS advertises. The BMS acknowledges the write, then restarts its Bluetooth module: measured on a JK02_32S
  (hw 19) the connection dropped about 5.6 s after the write and the BMS advertised the new name. Factory names can be
  longer than 13 characters (e.g. `51210CN43000593`) and can't be restored once changed
- `0x9C`: Sets the device password (device info bytes 62-77, 1-13 characters, factory default `1234`). The BMS only
  stores it: it is no Bluetooth pairing PIN and protects neither the connection nor writes
- `0x9F`: Sets the user data (device info bytes 102-117), a free text without any effect on the BMS, 1-13 bytes
- `0xA0`: Sets the settings password (device info bytes 118-133), see below
- `0xA2`: Sets the user data 2 (device info bytes 134-149, JK02_32S only), a free text like `0x9F`

Text writes (`0x9B`, `0x9C`, `0x9F`, `0xA0`, `0xA2`) carry the ASCII text in bytes 6-18 and its length in byte 5. The
BMS stores the text zero-padded to 16 bytes: writing `A` over `JK-BMS-1` reads back as `A` (JK02_32S hw 19), no
leftovers of the previous text. Factory texts can be longer than 13 bytes (e.g. `Input Userdata`) and can't be
restored once changed.

### Example Command Payloads

#### Device Info Command (0x97)
```
AA 55 90 EB     # Header
97              # Command
00              # Length
00 00 00 00     # Padding
00 00 00 00     # Padding
00 00           # Padding
XX              # Counter (sequence)
00 00           # Reserved
00              # CRC (sum8 of bytes 0-18)
```

#### Settings Password Command (0xA0)
```
AA 55 90 EB                          # Header
A0                                   # Command
06                                   # Length of the password
36 35 34 33 32 31                    # "654321"
00 00 00 00 00 00 00                 # Padding
55                                   # CRC (sum8 of bytes 0-18)
```

The JK app asks for the settings password before changing settings and compares it with device info bytes 118-133
itself; the BMS accepts writes without it. While the password is the factory default `123456` the BMS raises the
"Modify password in time" alarm (bit 19, red LED). Measured on a JK-B1A8S10P (hw 19H, sw 19.25): `0xA0` is
acknowledged, the BMS stores the password zero-padded to 16 bytes and clears the alarm within a second; writing
`123456` back raises it again. The PB firmware V19.27 does the same (it re-evaluates the alarm after every `0xA0`
write). `0x9C` sets the device password (bytes 62-77) instead and doesn't affect the alarm.

#### Cell Info Command (0x96)
```
AA 55 90 EB     # Header
96              # Command
00              # Length
00 00 00 00     # Padding
00 00 00 00     # Padding
00 00           # Padding
XX              # Counter (sequence)
00 00           # Reserved
00              # CRC (sum8 of bytes 0-18)
```

## Response Handling

### Frame Assembly
- Response frames are 300 bytes long. What looked like 320 byte frames on some devices is a frame followed by the
  20 byte command acknowledgement (see below)
- Responses are fragmented regardless of the MTU: a JK02_32S (hw 19) negotiates an MTU of 512 bytes but sends every
  300 byte frame as two notifications of 150 bytes, about 35 ms apart
- Each response frame starts with sequence: `0x55 0xAA 0xEB 0x90`
- The start sequence starts a new frame wherever it is within a notification; bytes in front of it and bytes received
  while no frame is in progress are dropped
- Frame validation uses CRC (sum of all bytes except CRC byte)
- All responses are received as notifications on characteristic `0xFFE1` (handle `0x05`)

### Other Notification Content
Besides the response frames the notifications carry:

- `41 54 0D 0A` (`AT\r\n`), several times per second, whether a command was sent or not (JK02_32S hw 19; not seen on
  JK02_24S hw 7.x, 8.x). It isn't answered (the JK app doesn't either). Answering `OK\r\n` doesn't stop it and keeps
  the BMS from starting the cell info stream.
- A 20 byte acknowledgement after every processed command. It has the structure of a command frame (preamble
  `AA 55 90 EB`, sum checksum in byte 19) with register `0xC8`, length `0x01` and a status as payload:
  `AA 55 90 EB C8 01 01 00 00 00 00 00 00 00 00 00 00 00 00 44`. It is sent 64-250 ms after a write and up to 488 ms
  after a request, once the response frames were sent. On a JK02_32S (hw 19) `0x96` is acknowledged after 364-488 ms
  (median 415 ms) and `0x97` after 166-335 ms (median 230 ms), whether the BMS is idle, balancing or discharging at
  5 A. JK02_32S devices (hw 19) answer `0x96` with the settings and the device info frame, JK02_24S devices
  (hw 7.x, 8.x) with the settings frame only, followed directly by the acknowledgement. A command the BMS dropped is
  not acknowledged. The acknowledgement only means the command was processed: a write to a register the model doesn't
  support (e.g. `0xB7` on a JK-B2A8S20P) is acknowledged too.
- Status `0x00` instead of `0x01` when the BMS rejects a command it received:
  `AA 55 90 EB C8 01 00 00 00 00 00 00 00 00 00 00 00 00 00 43`. Seen on a JK02_32S (hw 19) about 40 ms after a
  `0x9B` write with length byte 15 (at most 13 fit into the frame); the stored value stays unchanged. ESPHome logs a
  warning, also for any other status, and sends the next command right away. A frame that is neither 20 nor 300 bytes
  long (e.g. a 22 byte `0x9B` frame) gets no answer at all.

The BLE module packs whatever it has buffered into one notification, so these bytes may share a notification with
each other or with a frame: the JK app btsnoop logs contain `AT\r\n` + acknowledgement + `AT\r\n` and `AT\r\n`
right in front of a settings frame's start sequence.

### Response Frame Types
Response type is identified by byte[4]:
- `0x01`: Settings frame
- `0x02`: Cell info frame
- `0x03`: Device info frame

## CRC Calculation

The CRC is calculated by summing all bytes in the frame except the CRC byte itself:

```c
uint8_t crc(const uint8_t data[], const uint16_t len) {
  uint8_t crc = 0;
  for (uint16_t i = 0; i < len; i++) {
    crc = crc + data[i];
  }
  return crc;
}
```

## Error Handling

- Maximum allowed frame size is 320 bytes
- Frames exceeding this size are dropped
- CRC validation is performed on assembled frames
- Frames with invalid CRC are discarded

## Frame Types

### Cell Info Frame Specification (`JK02_32S`)

| Position (Bytes) | Length | Description | Format | Coefficient | Unit | Notes |
|-----------------:|-------:|-------------|--------|-------------|------|-------|
|              0-3 |      4 | Header | Raw | - | - | Fixed value: 0x55 0xAA 0xEB 0x90 |
|                4 |      1 | Record type | uint8 | - | - | Fixed value: 0x02 |
|                5 |      1 | Frame counter | uint8 | - | - | - |
|             6-69 |     64 | Cell voltages 1-32 | uint16 | 0.001 | V | 2 bytes per cell |
|            70-73 |      4 | Enabled cells bitmask | Raw | - | - | 32-bit LE; bit0=cell1 … bit31=cell32 |
|            74-75 |      2 | Average cell voltage | uint16 | 0.001 | V | Present in frame; ESPHome computes locally |
|            76-77 |      2 | Delta cell voltage | uint16 | 0.001 | V | Present in frame; ESPHome computes locally |
|               78 |      1 | Max voltage cell number | uint8 | 1 | - | Present in frame; ESPHome computes locally |
|               79 |      1 | Min voltage cell number | uint8 | 1 | - | Present in frame; ESPHome computes locally |
|           80-143 |     64 | Cell resistances 1-32 | uint16 | 0.001 | Ohm | 2 bytes per cell |
|          144-145 |      2 | Power tube temperature | int16 | 0.1 | °C | -2000 is published as unknown |
|          146-149 |      4 | Wire resistance warning bitmask | Raw | - | - | 32-bit LE; bit0=cell1 … bit31=cell32. Published via `text_sensor.wire_resistance_warning_bitmask_hex` |
|          150-153 |      4 | Battery voltage | uint32 | 0.001 | V | - |
|          154-157 |      4 | Battery power | uint32 | 0.001 | W | Raw field; ESPHome computes signed power from voltage × current instead |
|          158-161 |      4 | Charge current | int32 | 0.001 | A | - |
|          162-163 |      2 | Temperature Sensor 1 | int16 | 0.1 | °C | -2000 is published as unknown |
|          164-165 |      2 | Temperature Sensor 2 | int16 | 0.1 | °C | -2000 is published as unknown |
|          166-169 |      4 | Errors bitmask | uint32 | - | - | Little-endian; see errors bitmask notes below |
|          170-171 |      2 | Balance current | int16 | 0.001 | A | - |
|              172 |      1 | Balancing action | Raw | - | - | 0=Off, 1=Charging balancer, 2=Discharging balancer |
|              173 |      1 | State of charge | uint8 | 1 | % | - |
|          174-177 |      4 | Remaining capacity | uint32 | 0.001 | Ah | - |
|          178-181 |      4 | Nominal capacity | uint32 | 0.001 | Ah | - |
|          182-185 |      4 | Cycle count | uint32 | 1 | - | - |
|          186-189 |      4 | Total cycle capacity | uint32 | 0.001 | Ah | - |
|              190 |      1 | State of Health (SOH) | uint8 | 1 | % | - |
|              191 |      1 | Precharge status | Raw | - | - | 0=Off, 1=On |
|          192-193 |      2 | User alarm | uint16 | - | - | Logged only |
|          194-197 |      4 | Total runtime | uint32 | 1 | s | - |
|              198 |      1 | Charging MOSFET status | Raw | - | - | 0=Off, 1=On |
|              199 |      1 | Discharging MOSFET status | Raw | - | - | 0=Off, 1=On |
|          200-201 |      2 | User alarm 2 | uint16 | - | - | 16-bit LE, see user alarm 2 notes below |
|          202-203 |      2 | Discharge overcurrent protection release timer | uint16 | 1 | s | JK02_32S only |
|          204-205 |      2 | Discharge short circuit protection release timer | uint16 | 1 | s | JK02_32S only |
|          206-207 |      2 | Charge overcurrent protection release timer | uint16 | 1 | s | JK02_32S only |
|          208-209 |      2 | Charge short circuit protection release timer | uint16 | 1 | s | JK02_32S only |
|          210-211 |      2 | Undervoltage protection release timer | uint16 | 1 | s | JK02_32S only |
|          212-213 |      2 | Overvoltage protection release timer | uint16 | 1 | s | JK02_32S only |
|              214 |      1 | Temperature sensor presence bitmask | uint8 | - | - | Logged only; bit set = present; bit0=MOS, bit1-5=Sensors 1-5; unused inputs report 1 |
|              215 |      1 | Heating status | Raw | - | - | 0=Off, 1=On |
|          216-217 |      2 | Reserved | - | - | - | - |
|          218-219 |      2 | Emergency time countdown | uint16 | 1 | s | >0 = Emergency active |
|          226-229 |      4 | Battery voltage correction factor | float32 | - | - | Logged only; IEEE 754 single precision |
|          254-255 |      2 | Temperature Sensor 5 | int16 | 0.1 | °C | Mirrors the MOS temperature on devices without a fifth probe (e.g. JK-B1A8S10P) |
|          256-257 |      2 | Temperature Sensor 4 | int16 | 0.1 | °C | -2000 = probe not connected (published as unknown) |
|          258-259 |      2 | Temperature Sensor 3 | int16 | 0.1 | °C | -2000 = probe not connected (published as unknown) |
|          278-279 |      2 | Charge status time elapsed | uint16 | 1 | s | JK02_32S only |
|              280 |      1 | Charge status ID | uint8 | - | - | JK02_32S only; 0=Bulk, 1=Absorption, 2=Float |
|              281 |      1 | Dry contact switch status | Raw | - | - | JK02_32S only; see dry contact bitmask notes below |
|              299 |      1 | CRC checksum | uint8 | - | - | - |

Errors bitmask notes (little-endian):
- JK02_32S: bytes 166–169, 32-bit
- JK02_24S: bytes 136–137, 16-bit (bits 0–15 only; bits 16–31 are a JK02_32S extension)

Both variants share the same bit layout. Published as a zero-padded hex string via `text_sensor.errors_bitmask_hex` (e.g. `0x00000000`).

#### Errors bitmask bit layout

| Bit | Label | Notes |
|----:|-------|-------|
|  0 | Wire resistance | |
|  1 | MOSFET overtemperature | |
|  2 | Cell count is not equal to settings | |
|  3 | *(unused)* | |
|  4 | Battery is fully charged | |
|  5 | Battery pack overvoltage | |
|  6 | Charge overcurrent | |
|  7 | Charge short circuit | |
|  8 | Charge overtemperature | |
|  9 | Charge undertemperature | |
| 10 | Coprocessor communication error | |
| 11 | Cell undervoltage | |
| 12 | Battery pack undervoltage | |
| 13 | Discharge overcurrent | |
| 14 | Discharge short circuit | |
| 15 | Discharge overtemperature | |
| 16 | Charging MOSFET abnormal | JK02_32S only |
| 17 | Discharging MOSFET abnormal | JK02_32S only |
| 18 | GPS disconnected | JK02_32S only |
| 19 | Modify password in time | JK02_32S only. Set while the settings password is `123456`, see `0xA0` |
| 20 | Discharge on failed | JK02_32S only |
| 21 | Battery overtemperature | JK02_32S only |
| 22 | Temperature sensor anomaly | JK02_32S only |
| 23 | PL module anomaly | JK02_32S only |
| 24 | SCP release failed | JK02_32S only |
| 25 | Discharge OCP II | JK02_32S only |
| 26 | Discharge OCP III | JK02_32S only |
| 27 | Discharge undertemperature alarm | JK02_32S only |
| 28 | GPS remote lock | JK02_32S only |
| 29 | *(unused)* | JK02_32S only |
| 30 | *(unused)* | JK02_32S only |
| 31 | *(unused)* | JK02_32S only |

User alarm 2 notes for bytes 200-201 (JK02_32S only): published via `text_sensor.user_alarms` (the labels of the set
bits, separated by `;` like the errors) and `text_sensor.user_alarms_bitmask_hex` (e.g. `0x0000`). The matching bytes
of the JK02_24S layout (168-169) hold changing values like `0x0685` instead of an alarm bitmask and aren't published.
All captured frames report `0x0000`; the labels aren't confirmed with an active alarm yet. A charge undertemperature
protection sets `errors` bit 9 but neither this bitmask nor the user alarm word at bytes 192-193. **Open question:** some
JK app versions read these bit labels from bytes 192-193 ("User alarm") instead, and name bit 9 "BMS lost CAN
communication". A frame with an active user alarm will tell which word is right.

| Bit | Label |
|----:|-------|
|  0 | Temperature too high |
|  1 | Temperature too low |
|  2 | Temperature difference too large |
|  3 | Cell voltage too high |
|  4 | Cell voltage too low |
|  5 | Discharge overcurrent |
|  6 | Charge overcurrent |
|  7 | Temperature sensor failure |
|  8 | Charger communication failure |
|  9 | *(unused)* |
| 10 | Heating relay failure |
| 11 | Charger failure |
| 12 | Low temperature heating failure |
| 13 | Heater failure |

Dry contact bitmask notes for byte 281 (JK02_32S only):
- bit1 (0x02): DRY1 active
- bit2 (0x04): DRY2 active

### Device Info Frame Specification (`JK02_32S`)

| Position (Bytes) | Length | Description | Format | Coefficient | Unit | Notes |
|-----------------:|-------:|-------------|--------|-------------|------|-------|
|              0-3 |      4 | Frame header | hex | - | - | Fixed value: 0x55 0xAA 0xEB 0x90 |
|                4 |      1 | Frame type | uint8 | - | - | Fixed value: 0x03 |
|                5 |      1 | Frame counter | uint8 | - | - | Increments with each frame |
|             6-21 |     16 | Vendor ID | string | - | - | Null-terminated string (16 bytes including null) |
|            22-29 |      8 | Hardware version | string | - | - | Null-terminated string |
|            30-37 |      8 | Software version | string | - | - | Null-terminated string |
|            38-41 |      4 | Device uptime | uint32 | 1 | seconds | Little-endian |
|            42-45 |      4 | Power on count | uint32 | 1 | count | Little-endian |
|            46-61 |     16 | Device name | string | - | - | Null-terminated string, advertised name, set via `0x9B` |
|            62-77 |     16 | Device password | string | - | - | Null-terminated string, set via `0x9C` |
|            78-85 |      8 | Manufacturing date | string | - | - | Null-terminated string |
|           86-101 |     16 | Serial number | string | - | - | Null-terminated string |
|          102-117 |     16 | User data | string | - | - | Null-terminated string, set via `0x9F` |
|          118-133 |     16 | Settings password | string | - | - | Null-terminated string, set via `0xA0` |
|          134-149 |     16 | User data 2 | string | - | - | Null-terminated string, set via `0xA2`, JK02_32S only |
|          150-181 |     32 | Supported commands | bitmask | - | - | Bit N (byte 150 + N / 8, bit N % 8) set: the BMS supports command N, see notes below |
|          182-183 |      2 | Dealer ID | uint16 | - | - | Little-endian. The JK app refuses devices with a dealer ID other than 0 |
|              184 |      1 | UART1M Protocol number | uint8 | - | - | Protocol version |
|              185 |      1 | CAN Protocol number | uint8 | - | - | Protocol version |
|              218 |      1 | UART2M Protocol number | uint8 | - | - | Protocol version |
|              219 |      1 | UART2M Protocol enable | uint8 | - | - | Enable flag |
|              234 |      1 | LCD buzzer trigger | uint8 | - | - | Trigger setting |
|              235 |      1 | DRY1 Trigger | uint8 | - | - | Trigger setting |
|              236 |      1 | DRY2 Trigger | uint8 | - | - | Trigger setting |
|              237 |      1 | UART protocol library version | uint8 | - | - | Protocol version |
|          238-241 |      4 | LCD Buzzer Trigger Value | uint32 | - | - | Little-endian |
|          242-245 |      4 | LCD Buzzer Release Value | uint32 | - | - | Little-endian |
|          246-249 |      4 | DRY1 Trigger Value | uint32 | - | - | Little-endian |
|          250-253 |      4 | DRY1 Release Value | uint32 | - | - | Little-endian |
|          254-257 |      4 | DRY2 Trigger Value | uint32 | - | - | Little-endian |
|          258-261 |      4 | DRY2 Release Value | uint32 | - | - | Little-endian |
|          262-265 |      4 | Data Stored Period | uint32 | - | - | Little-endian |
|              266 |      1 | RCV Time | uint8 | 0.1 | hours | Request Charge Voltage Time |
|              267 |      1 | RFV Time | uint8 | 0.1 | hours | Request Float Voltage Time |
|              268 |      1 | CAN protocol library version | uint8 | - | - | Protocol version |
|              298 |      1 | Protocol version (`protocolVer`) | uint8 | - | - | See notes below |
|              299 |      1 | CRC checksum | uint8 | - | - | - |

Notes for bytes 150-181: the JK app hides settings and controls whose command bit is cleared. Captured devices
clear e.g. the GPS (`0x29`, `0x35`, `0x36`) and special charger (`0x2C`) commands and set the commands of the
features they have, like heating (`0x27`) and emergency mode (`0x6B`). The bits don't match the commands
`jk_bms_ble` writes in every case, e.g. no captured device sets `0x6E`/`0x6F` (SOC/SOH calibration). Published via
`text_sensor.supported_commands_bitmask_hex` as one 256-bit little-endian value, most significant byte first like
the errors bitmask: bit N of the value is command N. Captured values:

| Software version | Supported commands |
|------------------|--------------------|
| 14.20 | `0x0000000000000100001FFEE7D8C0000000001F90000000000201E9AFFFFFFFFE` |
| 15.38 | `0x0000000000000100003FFEE7D8C0000000001F9000000000021DE98FFFFFFFFE` |
| 19.27 | `0x000000000000000000EFFEF7D8C0000000001F90000000000F8DE9AFFFFFFFFF` |

Notes for byte 298: the JK app (6.3.01) reads this byte from the first device info frame. `2` selects the
`JK02_32S` layout. `0` makes the app look up the device model (bytes 6-21) in two allowlists: known new models use
`JK02_32S`, known old models (mostly with a `JK-` instead of a `JK_` prefix) use `JK02_24S` and are converted to the
new layout by the app. Unknown models and other values are rejected. Most captured devices report `0` with both
layouts, so this byte alone doesn't identify the layout. `jk_bms_ble` derives the expected layout from the software
version instead (`< 11` → `JK02_24S`, `>= 11` → `JK02_32S`) and warns about a mismatch.

### Settings Frame Specification (`JK02_32S`)

| Position (Bytes) | Length | Description | Format | Coefficient | Unit | Notes |
|-----------------:|-------:|-------------|--------|-------------|------|-------|
|              0-3 |      4 | Header | hex | - | - | 0x55 0xAA 0xEB 0x90 |
|                4 |      1 | Frame type | hex | - | - | 0x01 |
|                5 |      1 | Frame counter | uint8 | - | - | - |
|              6-9 |      4 | Smart sleep voltage | uint32 | 0.001 | V | - |
|            10-13 |      4 | Cell UVP (undervoltage protection) | uint32 | 0.001 | V | - |
|            14-17 |      4 | Cell UVPR (undervoltage protection recovery) | uint32 | 0.001 | V | - |
|            18-21 |      4 | Cell OVP (overvoltage protection) | uint32 | 0.001 | V | - |
|            22-25 |      4 | Cell OVPR (overvoltage protection recovery) | uint32 | 0.001 | V | - |
|            26-29 |      4 | Balance trigger voltage | uint32 | 0.001 | V | - |
|            30-33 |      4 | SOC 100% voltage | uint32 | 0.001 | V | - |
|            34-37 |      4 | SOC 0% voltage | uint32 | 0.001 | V | - |
|            38-41 |      4 | Cell request charge voltage (RCV) | uint32 | 0.001 | V | - |
|            42-45 |      4 | Cell request float voltage (RFV) | uint32 | 0.001 | V | - |
|            46-49 |      4 | Power off voltage | uint32 | 0.001 | V | - |
|            50-53 |      4 | Max charge current | uint32 | 0.001 | A | - |
|            54-57 |      4 | Charge OCP delay | uint32 | 1.0 | s | - |
|            58-61 |      4 | Charge OCP recovery time | uint32 | 1.0 | s | - |
|            62-65 |      4 | Max discharge current | uint32 | 0.001 | A | - |
|            66-69 |      4 | Discharge OCP delay | uint32 | 1.0 | s | - |
|            70-73 |      4 | Discharge OCP recovery time | uint32 | 1.0 | s | - |
|            74-77 |      4 | Short circuit protection recovery time | uint32 | 1.0 | s | - |
|            78-81 |      4 | Max balance current | uint32 | 0.001 | A | - |
|            82-85 |      4 | Charge OTP | uint32 | 0.1 | °C | - |
|            86-89 |      4 | Charge OTP recovery | uint32 | 0.1 | °C | - |
|            90-93 |      4 | Discharge OTP | uint32 | 0.1 | °C | - |
|            94-97 |      4 | Discharge OTP recovery | uint32 | 0.1 | °C | - |
|           98-101 |      4 | Charge UTP | int32 | 0.1 | °C | - |
|          102-105 |      4 | Charge UTP recovery | int32 | 0.1 | °C | - |
|          106-109 |      4 | Power tube OTP | int32 | 0.1 | °C | - |
|          110-113 |      4 | Power tube OTP recovery | int32 | 0.1 | °C | - |
|          114-117 |      4 | Cell count | uint8 | 1.0 | - | Only first byte used |
|          118-121 |      4 | Charge switch | bool | - | - | Only first byte used |
|          122-125 |      4 | Discharge switch | bool | - | - | Only first byte used |
|          126-129 |      4 | Balancer switch | bool | - | - | Only first byte used |
|          130-133 |      4 | Nominal battery capacity | uint32 | 0.001 | Ah | - |
|          134-137 |      4 | Short circuit protection delay | uint32 | 1.0 | μs | - |
|          138-141 |      4 | Start balance voltage | uint32 | 0.001 | V | - |
|          142-269 |    128 | Connection wire resistance (1-32) | uint32 | 0.001 | mΩ | 32 x 4-byte values (raw value in µΩ) |
|          270-273 |      4 | Device address | uint32 | - | - | - |
|          274-277 |      4 | Precharge time | uint32 | 1 | s | - |
|          278-281 |      4 | (Reserved) | - | - | - | - |
|          282-283 |      2 | Controls bitmask | uint16 | - | - | See bitmask notes |
|              284 |      1 | Heating start temperature | int8 | 1 | °C | - |
|              285 |      1 | Heating stop temperature | int8 | 1 | °C | - |
|              286 |      1 | Smart sleep | uint8 | - | h | - |
|              287 |      1 | Data field enable control 0 | uint8 | - | - | - |
|          288-295 |      8 | (Unknown) | - | - | - | - |
|              296 |      1 | Discharge UTP | int8 | 1 | °C | Write register 0x3A |
|              297 |      1 | Discharge UTP recovery | int8 | 1 | °C | Write register 0x3B |
|              298 |      1 | (Unknown) | - | - | - | - |
|              299 |      1 | CRC checksum | uint8 | - | - | - |

Bitmask notes for bytes 282-283:
- bit0: Heating enabled (1)
- bit1: Disable temperature sensors (2)
- bit2: GPS Heartbeat (4)
- bit3: Port switch (1: RS485, 0: CAN) (8)
- bit4: Display always on (16)
- bit5: Special charger (32)
- bit6: Smart sleep (64)
- bit7: Disable PCL module (128)
- bit8: Timed stored data (256)
- bit9: Charging float mode (512)
- bit10-15: Reserved
