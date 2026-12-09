/*
 * UART_CircularBuffer.c
 *
 * See UART_CircularBuffer.h for the diagram and the formulas.
 */

#include "UART_CircularBuffer.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

// Call this once after MX_USARTx_UART_Init()
void UART_CircularBuffer_init(UART_CircularBuffer* buf, UART_HandleTypeDef* huart, uint8_t* dataBuf, int16_t size) {
  buf->HUART = huart;
  buf->Buffer = dataBuf;
  buf->Size = size;
  buf->Overflow = 0;
  buf->RPos = 0;
  buf->WPos = 0;
  buf->InReceive = 0;
  buf->InTransmit = 0;
}

// The two formulas from the header, no hardware check
int16_t UART_CircularBuffer_availableUncheck(UART_CircularBuffer* buf) {
  return buf->Size * buf->Overflow + buf->WPos - buf->RPos;
}
int16_t UART_CircularBuffer_spaceUncheck(UART_CircularBuffer* buf) {
  return buf->Size * (!buf->Overflow) + buf->RPos - buf->WPos;
}

// RX side: look how many bytes the DMA/IT already received,
// move WPos forward by that and return what can be read
int16_t UART_CircularBuffer_available(UART_CircularBuffer* buf) {
  int16_t bytesLen = buf->HUART->hdmarx ? 
                      buf->PendingBytes - __HAL_DMA_GET_COUNTER(buf->HUART->hdmarx) :
                      buf->PendingBytes - buf->HUART->RxXferCount;
  
  if (bytesLen > 0) {
    UART_CircularBuffer_moveWritePos(buf, bytesLen);
    buf->PendingBytes -= bytesLen;
  }
  
  return UART_CircularBuffer_availableUncheck(buf);
}
// TX side: look how many bytes were already sent,
// move RPos forward by that and return the free space
int16_t UART_CircularBuffer_space(UART_CircularBuffer* buf) {
  int16_t bytesLen = buf->HUART->hdmatx ? 
                      buf->PendingBytes - __HAL_DMA_GET_COUNTER(buf->HUART->hdmatx) :
                      buf->PendingBytes - buf->HUART->TxXferCount;
  
  if (bytesLen > 0) {
    UART_CircularBuffer_moveReadPos(buf, bytesLen);
    buf->PendingBytes -= bytesLen;
  }
  
  return UART_CircularBuffer_spaceUncheck(buf);
}

// If the data goes past the end of the array it is copied in two parts
UART_CircularBuffer_Result UART_CircularBuffer_writeBytes(UART_CircularBuffer* buf, uint8_t* data, uint32_t len) {
  if (UART_CircularBuffer_space(buf) < len) {
    return UART_CircularBuffer_Result_NoSpace;
  }
  
  if (buf->WPos + len >= buf->Size) {
    int16_t tmpLen = buf->Size - buf->WPos;
    
    memcpy(&buf->Buffer[buf->WPos], data, tmpLen);
    data += tmpLen;
    len -= tmpLen;
    // buf->WPos = (buf->WPos + tmpLen) % buf->Size
    buf->WPos = 0;
    buf->Overflow = 1;
  }
  
  if (len > 0) {
    memcpy(&buf->Buffer[buf->WPos], data, len);
    buf->WPos += len;
  }
    
  return UART_CircularBuffer_Result_Ok;
}
UART_CircularBuffer_Result UART_CircularBuffer_readBytes(UART_CircularBuffer* buf, uint8_t* data, uint32_t len) {
  if (UART_CircularBuffer_available(buf) < len) {
    return UART_CircularBuffer_Result_NoAvailable;
  }
  
  if (buf->RPos + len >= buf->Size) {
    int16_t tmpLen = buf->Size - buf->RPos;
    
    memcpy(data, &buf->Buffer[buf->RPos], tmpLen);
    data += tmpLen;
    len -= tmpLen;
    // buf->RPos = (buf->RPos + tmpLen) % buf->Size
    buf->RPos = 0;
    buf->Overflow = 0;
  }
  
  if (len > 0) {
    memcpy(data, &buf->Buffer[buf->RPos], len);
    buf->RPos += len;
  }
    
  return UART_CircularBuffer_Result_Ok;
}

// Like printf, but into the buffer. Max 63 chars because of temp[64]
UART_CircularBuffer_Result UART_CircularBuffer_writeFmt(UART_CircularBuffer* buf, const char* fmt, ...) {
  char temp[64];
  
  va_list args;
  va_start(args, fmt);
  int16_t len = vsnprintf(temp, sizeof(temp) - 1, fmt, args);
  va_end(args);
  
  return UART_CircularBuffer_writeBytes(buf, (uint8_t*) temp, len);
}


// Only used for steps that don't go past the end (DMA transfers never do)
void UART_CircularBuffer_moveWritePos(UART_CircularBuffer* buf, int16_t step) {
  buf->WPos += step;
  if (buf->WPos >= buf->Size) {
    buf->WPos = 0;
    buf->Overflow = 1;
  }
}

void UART_CircularBuffer_moveReadPos(UART_CircularBuffer* buf, int16_t step) {
  buf->RPos += step;
  if (buf->RPos >= buf->Size) {
    buf->RPos = 0;
    buf->Overflow = 0;
  }
}
// How much can be read / written in one piece without wrapping.
// DMA can't jump back to index 0, so the transfers are sized with these
int16_t UART_CircularBuffer_directAvailable(UART_CircularBuffer* buf) {
  return buf->Overflow ? buf->Size - buf->RPos :
                         buf->WPos - buf->RPos;
}
int16_t UART_CircularBuffer_directSpace(UART_CircularBuffer* buf) {
  return buf->Overflow ? buf->RPos - buf->WPos :
                         buf->Size - buf->WPos;
}
uint8_t* UART_CircularBuffer_getReadDataPtr(UART_CircularBuffer* buf) {
  return &buf->Buffer[buf->RPos];
}
uint8_t* UART_CircularBuffer_getWriteDataPtr(UART_CircularBuffer* buf) {
  return &buf->Buffer[buf->WPos];
}

// Searches the first part (RPos to end) and, if the data wraps, the second part
int16_t UART_CircularBuffer_findByte(UART_CircularBuffer* buf, uint8_t val) {
  if (UART_CircularBuffer_available(buf) <= 0) {
    return -1;
  }
  
  int16_t offset = 0;
  int16_t len = UART_CircularBuffer_directAvailable(buf);
  uint8_t* base = UART_CircularBuffer_getReadDataPtr(buf);
  uint8_t* p = memchr(base, val, len);
  
  if (p == NULL && buf->Overflow) {
    offset = len;
    base = buf->Buffer;
    len = buf->WPos;
    p = memchr(base, val, len);
  }
  
  return p == NULL ? -1 : (int16_t)(p - base) + offset;
}

// --------------------- UART Rx APIs --------------------------
// Starts receiving into the free space at WPos
void UART_CircularBuffer_receive(UART_CircularBuffer* buf) {
  if (!buf->InReceive) {
    buf->PendingBytes = UART_CircularBuffer_directSpace(buf);
    if (buf->PendingBytes > 0) {
      buf->InReceive = 1;
      // Check IT or DMA
      if (buf->HUART->hdmarx) {
        HAL_UART_Receive_DMA(
            buf->HUART, 
            UART_CircularBuffer_getWriteDataPtr(buf), 
            buf->PendingBytes
        );
      }
      else {
        HAL_UART_Receive_IT(
            buf->HUART, 
            UART_CircularBuffer_getWriteDataPtr(buf), 
            buf->PendingBytes
        );
      }
    }
  }
}
// Call this from HAL_UART_RxCpltCallback
void UART_CircularBuffer_handleRx(UART_CircularBuffer* buf) {
  if (buf->InReceive) {
    buf->InReceive = 0;
    UART_CircularBuffer_moveWritePos(buf, buf->PendingBytes);
    UART_CircularBuffer_receive(buf);
  }
}
// --------------------- UART Tx APIs --------------------------
// Starts sending the data at RPos, if nothing is being sent right now
void UART_CircularBuffer_transmit(UART_CircularBuffer* buf) {
  if (!buf->InTransmit) {
    buf->PendingBytes = UART_CircularBuffer_directAvailable(buf);
    if (buf->PendingBytes > 0) {
      buf->InTransmit = 1;
      // Check IT or DMA
      if (buf->HUART->hdmatx) {
        HAL_UART_Transmit_DMA(
            buf->HUART, 
            UART_CircularBuffer_getReadDataPtr(buf), 
            buf->PendingBytes
        );
      }
      else {
        HAL_UART_Transmit_IT(
            buf->HUART, 
            UART_CircularBuffer_getReadDataPtr(buf), 
            buf->PendingBytes
        );
      }
    }
  }
}
// Call this from HAL_UART_TxCpltCallback, it sends the next part
void UART_CircularBuffer_handleTx(UART_CircularBuffer* buf) {
  if (buf->InTransmit) {
    buf->InTransmit = 0;
    UART_CircularBuffer_moveReadPos(buf, buf->PendingBytes);
    UART_CircularBuffer_transmit(buf);
  }
}

void UART_CircularBuffer_ResetIO(UART_CircularBuffer* buf)
{
	buf -> InReceive = 0;
	buf -> InTransmit = 0;
	buf -> RPos = 0;
	buf -> WPos = 0;
	buf -> PendingBytes = 0;
	buf -> Overflow = 0;
}
