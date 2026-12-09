# GPS Clock on STM32F4 Discovery (NEO-6M + Character LCD)

This project reads data from a GPS module over UART, pulls the time and date out of the NMEA sentences, and shows them on a 16x2 character LCD. It sounds simple, and in the end the code is not huge, but getting there taught me a lot about UART, DMA, debugging, and how GPS modules actually behave in real life.

## Before you start

This project is part of a series, and it builds directly on two earlier ones:

- **ALCD project**: the driver for the character LCD (`ALCD.h` / `ALCD.c`). I use functions like `ALCD_init()`, `ALCD_Clear()` and `ALCD_printfXY()` here without explaining them again.
- **UART project**: the UART circular buffer with DMA (`UART_CircularBuffer.h` / `.c`). All the receiving is done through it, so if `UART_CircularBuffer_findByte()` or `UART_CircularBuffer_readBytes()` look unfamiliar, have a look at that project first.

If you already know those two, this one will be easy to follow.

## Hardware

- **STM32F4 Discovery** board (STM32F407VG)
- **GPS module NEO-6M-0-001** on a GY-GPS6MV2 breakout board, with the small ceramic patch antenna (u.FL connector)
- **ALCD**: 16x2 character LCD (HD44780 compatible)
- Jumper wires and a breadboard

### Wiring

| GPS board | STM32F4 Discovery |
|-----------|-------------------|
| VCC       | 5V (the board has its own 3.3V regulator) or 3V |
| GND       | GND |
| TX        | **PA3** (USART2_RX) |
| RX        | PA2 (USART2_TX), optional, only needed if you want to send commands to the module |

The LCD is wired the same way as in the ALCD project.

A few things I learned the hard way:

- **TX goes to RX.** The GPS TX pin goes to the RX pin of the STM32 (PA3).
- **Common ground is a must.** Without a shared GND you get random garbage.
- The GPS UART runs at **3.3V logic**, so it connects directly to the STM32. Don't drive the GPS RX pin from a 5V board like an Arduino Uno. The module's input pins are only rated up to 3.6V.
- The antenna connector snaps straight down. Don't push it in at an angle, and never pull it off by the cable.

## Software

- **STM32CubeMX**: pin and peripheral configuration (USART2, DMA, clock)
- **STM32CubeIDE**
- **Keil uVision**: building, flashing and debugging
- **u-center v26.10**: for looking at the raw GPS output on the PC before writing any code

### CubeMX settings

- System clock: HSI -> PLL, 168 MHz
- USART2: Asynchronous, **9600 baud, 8N1**, no flow control
- DMA: USART2_RX on DMA1 Stream 5
- NVIC: DMA1 Stream 5 interrupt enabled. Also enable the USART2 global interrupt, so the error callback actually gets called.

## How the code works

The whole thing runs in the main loop and works in two phases.

### Phase 1: Read a full line

The GPS sends text lines (NMEA sentences) about once per second, and each one ends with `\r\n`. The DMA keeps filling the circular buffer in the background. In the main loop I check whether a `\n` has arrived yet:

```c
int16_t idx = UART_CircularBuffer_findByte(&UART2Rx, '\n');
```

If it has, I copy that complete line into a local `line[]` array and terminate it with `'\0'` so it becomes a normal C string.

### Phase 2: Find out what kind of message it is

Every NMEA line looks like this:

```
$GNRMC,183845.000,A,4758.72429,N,00848.91374,E,0.59,147.78,091226,,,A,V*08
```

The first two letters after `$` are the talker ID (`GP` = GPS, `BD` = BeiDou, `GN` = combined) and the next three tell you the sentence type. I don't care about the talker ID, so I skip the first 3 characters and compare only the type:

```c
if (strncmp(&line[GPS_MSG_OFFSET], "RMC", 3) == 0)
```

This way `$GPRMC` and `$GNRMC` are handled the same way. Right now **RMC** is processed, **GGA** has an empty function waiting for the next step, and everything else is ignored.

### Getting the time and date out of RMC

In RMC the fields are separated by commas:

- after the **1st comma**: time, `hhmmss.sss` (UTC)
- after the **9th comma**: date, `ddmmyy`

Two small helper functions do the work:

- `Str_indexOfAt(str, ',', n)` returns a pointer to the n-th comma
- `Str_ConvertNumFix(str, len)` turns a fixed number of digit characters into a number (`"18"` -> `18`)

The results go into two structs, `GPSTime` and `GPSDate`, and then onto the LCD: time on the first row, date on the second. The GPS always gives UTC, so I add one hour for German winter time.

## What you will see when you power it on

Don't panic if nothing useful shows up at first. This is normal:

1. Right after power-on, all the fields are empty: `$GNRMC,,V,,,,,,,,,,N,V*37`
2. After a while the module gets the time from the first satellite, but still no position (`V` = no valid fix).
3. Once it sees enough satellites with good signal, the `V` changes to `A` and the LED on the GPS board starts blinking once per second.

The first fix (cold start) can take several minutes, and **it needs a view of the sky**. Indoors, far from the window, mine found almost nothing. On the windowsill or outside it worked. Keep the antenna away from the laptop and USB cables too. They make noise right on the GPS frequency.

## Things I learned along the way

- **Don't single-step through a live UART stream.** When the CPU is halted in the debugger, the DMA keeps writing into the buffer, so after pressing F10 a couple of times everything looks like nonsense. It isn't the code. Let the program run and watch a global variable with *Periodic Window Update* in Keil instead.
- **`0 * anything = 0`.** My first number conversion used `*` instead of `+` (`z = z*10 * digit`) and the LCD showed `00:00:00` forever.
- **`strchr` returns a pointer *to* the character it finds.** If you search again from that same pointer, you find the same comma again. You have to step past it with `str++` first.
- **My "NEO-6M" is not an original u-blox.** It sends `$GN...` and `$BDGSV` sentences (a real NEO-6M is GPS only) and reports `MA=CASIC` in a `$GPTXT` line. So it's a compatible clone chip. NMEA parsing works exactly the same, but u-blox UBX configuration commands probably won't. These chips use `$PCAS` commands instead.

## References

- u-blox NEO-6 Data Sheet (GPS.G6-HW-09005)
- u-blox 6 Receiver Description and Protocol Specification (GPS.G6-SW-10018)
- STM32F407VG datasheet, RM0090 reference manual, UM1472 (STM32F4 Discovery user manual)
