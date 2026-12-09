# STM32 Projects

Example projects for the STM32F407VG Discovery board, built with STM32CubeIDE.
Some projects also include a Keil uVision 5 project.

## Projects

- **[1-ALCD](1-ALCD)**: 16x2 character LCD driver (4-bit mode, HD44780)
- **[2-UART](2-UART)**: UART communication examples (see below)
- **[3-GPS](3-GPS)**: GPS clock, shows the time and date from a NEO-6M module on a 16x2 LCD

### 2-UART

- **[1-UARTEcho](2-UART/1-UARTEcho)**: echo received bytes back, polling mode
- **[2-UARTEchoInterrupt](2-UART/2-UARTEchoInterrupt)**: echo using receive interrupts
- **[3-UARTEchoDMA](2-UART/3-UARTEchoDMA)**: echo using DMA transfers
- **[4-UART-ReadLine-IT-SingleBuff](2-UART/4-UART-ReadLine-IT-SingleBuff)**: read a line of text with interrupts and one buffer
- **[5-UART-ReadLine-IT-SingleBuff-Advanced](2-UART/5-UART-ReadLine-IT-SingleBuff-Advanced)**: same as 4, with an extended implementation
- **[6-UART-ReadLine-IT-MultiBuff](2-UART/6-UART-ReadLine-IT-MultiBuff)**: read lines with interrupts and multiple buffers
- **[7-UART-ReadLine-MultiBuff-Advanced](2-UART/7-UART-ReadLine-MultiBuff-Advanced)**: same as 6, with an extended implementation
- **[8-UART-ReadLine-DMA-CircularBuffer](2-UART/8-UART-ReadLine-DMA-CircularBuffer)**: read lines using DMA with a circular buffer

## Hardware

- STM32F407G-DISC1 board, programmed over the on-board ST-Link
- 16x2 HD44780-compatible LCD (for 1-ALCD and 3-GPS)
- USB-to-serial adapter or terminal program (for the UART projects)
- NEO-6M GPS module (for 3-GPS)

## How to open a project

1. Clone the repo: `git clone https://github.com/Tirdad371/STM32-Projects.git`
2. In STM32CubeIDE: File -> Import -> Existing Projects into Workspace
3. Select the project folder and build