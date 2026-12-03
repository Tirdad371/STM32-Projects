# UART Circular Buffer (STM32 HAL)

A small FIFO ring buffer for receiving UART data on STM32 using HAL with DMA or interrupts. Data arrives in the background, and the main loop reads it whenever it's ready, for example one line at a time.

## Basic idea

A fixed array of `Size` bytes is used as a ring with two indices:

- **WPos**: where the next received byte is written (moved by the UART/DMA side)
- **RPos**: where the next byte is read from (moved by the application)

When an index reaches the end of the array, it wraps back to `0`.

### The Overflow flag

`RPos == WPos` can mean **empty** or **full**. The `Overflow` flag tells them apart:

- set to `1` when **WPos wraps** (the writer is one lap ahead of the reader)
- set to `0` when **RPos wraps** (the reader has caught up to the same lap)

```
        Overflow = 0                       Overflow = 1
 |.......#############.........|   |######.................######|
 0       R            W        S   0     W                 R     S
```

This gives two branch-free formulas, and all `Size` bytes can be used:

```
Available = Size * Overflow  + WPos - RPos     // bytes ready to read
Space     = Size * !Overflow + RPos - WPos     // bytes free to write
```

## Overall flow

```
 Hercules / PC ──UART──► DMA writes into Buffer[WPos...]
                                │
          main loop polls DMA counter ─► advances WPos
                                │
          findByte('\n') ─► readBytes() ─► advances RPos ─► process / echo
                                │
          DMA transfer complete ─► HAL_UART_RxCpltCallback
                                       └─► handleRx(): finalize WPos,
                                           start next receive
```

1. **Init**: `UART_CircularBuffer_init()` attaches the buffer memory and the UART handle.
2. **Start receive**: `UART_CircularBuffer_receive()` starts a DMA (or IT) transfer into the free space from `WPos` up to the end of the array or up to `RPos`. That length is stored in `PendingBytes`.
3. **Live progress**: each call to `UART_CircularBuffer_available()` compares `PendingBytes` with the DMA's remaining counter. Bytes that have already arrived are committed by moving `WPos`, so data can be read before the transfer finishes.
4. **Read**: the application searches for a delimiter with `findByte()` and copies the data out with `readBytes()`, which moves `RPos`.
5. **Transfer complete**: the HAL calls `HAL_UART_RxCpltCallback()`, which calls `handleRx()`. This commits any remaining bytes, wraps `WPos` if needed, and immediately starts the next receive. Without this step, reception stops.

## Usage

```c
static uint8_t uart2RxBuf[100];
static UART_CircularBuffer uart2Rx;

UART_CircularBuffer_init(&uart2Rx, &huart2, uart2RxBuf, sizeof(uart2RxBuf));
UART_CircularBuffer_receive(&uart2Rx);

while (1) {
  if (UART_CircularBuffer_available(&uart2Rx) > 0) {
    int16_t idx = UART_CircularBuffer_findByte(&uart2Rx, '\n');
    if (idx >= 0) {
      char line[32];
      int16_t len = idx + 1;               // include '\n'
      if (len <= sizeof(line)) {
        UART_CircularBuffer_readBytes(&uart2Rx, (uint8_t*)line, len);
        HAL_UART_Transmit(&huart2, (uint8_t*)line, len, HAL_MAX_DELAY);
      }
    }
  }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef* huart) {
  if (huart == uart2Rx.HUART) {
    UART_CircularBuffer_handleRx(&uart2Rx);
  }
}
```

## API overview

| Function | Purpose |
|---|---|
| `init` | Attach buffer memory and UART handle |
| `receive` / `handleRx` | Start reception / restart it when a transfer completes |
| `available` / `space` | Bytes readable / writable (syncs with the DMA counter first) |
| `readBytes` / `writeBytes` | Copy data out of / into the ring, handling the wrap |
| `findByte` | Offset of a byte (e.g. `'\n'`) from `RPos`, or `-1` |
| `directAvailable` / `directSpace` | Contiguous bytes before the next wrap |
| `moveReadPos` / `moveWritePos` | Advance an index manually (zero-copy use) |

## Notes

- Set the RX DMA to **Normal** mode, not Circular. The code restarts each transfer itself.
- The callback must match the UART you actually use, e.g. compare `huart` against `buf->HUART`.
- When testing with Hercules, end each message with a newline: `text$0D$0A`.
- Check that a line fits in your destination buffer before calling `readBytes`.
- Add a `HAL_UART_ErrorCallback` that restarts reception, because a UART error aborts the DMA transfer.
