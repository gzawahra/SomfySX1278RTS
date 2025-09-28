// **********************************************************************************
// Somfy RTS Arduino library compatible with generic AM 433.42Mhz transmitter or SX1278
// **********************************************************************************
// Copyright Gibran ZAWAHRA (2025)
// Based on previous work:
// https://github.com/etimou/SomfyRTS
// https://github.com/Nickduino/Somfy_Remote
// https://github.com/kobuki/RFM69OOK 
//
// **********************************************************************************
// License
// **********************************************************************************
// This program is free software; you can redistribute it
// and/or modify it under the terms of the GNU General
// Public License as published by the Free Software
// Foundation; either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will
// be useful, but WITHOUT ANY WARRANTY; without even the
// implied warranty of MERCHANTABILITY or FITNESS FOR A
// PARTICULAR PURPOSE. See the GNU General Public
// License for more details.
//
// You should have received a copy of the GNU General
// Public License along with this program.
// If not, see <http://www.gnu.org/licenses/>.
//
// Licence can be viewed at
// http://www.gnu.org/licenses/gpl-3.0.txt
//
// Please maintain this license information along with authorship
// and copyright notices in any redistribution of this code
// **********************************************************************************


#include "SomfySX1278RTS.h"
#include <EEPROM.h>

#if defined(ARDUINO_ARCH_ESP32)
  #include "soc/gpio_reg.h"   // register defs

  // atomic set/clear of an output bit
  #define TRANSMIT_HIGH(pin) do {                                  \
    if ((pin) < 32) REG_WRITE(GPIO_OUT_W1TS_REG, BIT(pin));         \
    else            REG_WRITE(GPIO_OUT1_W1TS_REG, BIT((pin) - 32)); \
  } while (0)

  #define TRANSMIT_LOW(pin)  do {                                  \
    if ((pin) < 32) REG_WRITE(GPIO_OUT_W1TC_REG, BIT(pin));         \
    else            REG_WRITE(GPIO_OUT1_W1TC_REG, BIT((pin) - 32)); \
  } while (0)

#elif defined(ESP8266)
  // ESP8266 fast macros (if you ever target it)
  #define TRANSMIT_HIGH(pin) (GPOS = (1U << (pin)))
  #define TRANSMIT_LOW(pin)  (GPOC = (1U << (pin)))

#elif defined(__AVR_ATmega2560__)
  // example only; adjust to your actual port/pin
  #define TRANSMIT_HIGH(pin) (PORTE |=  (1U << (pin)))
  #define TRANSMIT_LOW(pin)  (PORTE &= ~(1U << (pin)))

#else
  // portable fallback
  #define TRANSMIT_HIGH(pin) digitalWrite((pin), HIGH)
  #define TRANSMIT_LOW(pin)  digitalWrite((pin), LOW)
#endif
void SomfySX1278RTS::initRadio() {
  pinMode(_pinTx, OUTPUT);

  // if (_transmitterType == TSR_SX1278)
  // {

  //   radio.initialize();
  //   radio.transmitBegin();
  //   //radio.setFrequencyMHz(868.88);
  //   radio.setFrequencyMHz(433.42);
  //   radio.setPowerLevel(20);
  // }
}

void SomfySX1278RTS::configRTS(unsigned int EEPROM_address, unsigned long RTS_address) {
  _EEPROM_address = EEPROM_address;
  _RTS_address = RTS_address;
}


void SomfySX1278RTS::buildFrameSomfy() {
  uint16_t Code;
  EEPROM.get(_EEPROM_address + 2 * _virtualRemoteNumber, Code);
  frame[0] = 0xA7; // Encryption key. Doesn't matter much
  frame[1] = _actionCommand << 4;  // Which button did  you press? The 4 LSB will be the checksum
  frame[2] = Code >> 8;    // Rolling code (big endian)
  frame[3] = Code;         // Rolling code
  frame[4] = _RTS_address + _virtualRemoteNumber >> 16; // Remote address
  frame[5] = _RTS_address + _virtualRemoteNumber >>  8; // Remote address
  frame[6] = _RTS_address + _virtualRemoteNumber;     // Remote address

  Serial.print("Frame         : ");
  for (byte i = 0; i < 7; i++) {
    if (frame[i] >> 4 == 0) { //  Displays leading zero in case the most significant
      Serial.print("0");     // nibble is a 0.
    }
    Serial.print(frame[i],HEX); Serial.print(" ");
  }

  // Checksum calculation: a XOR of all the nibbles
  byte checksum = 0;
  for (byte i = 0; i < 7; i++) {
    checksum = checksum ^ frame[i] ^ (frame[i] >> 4);
  }
  checksum &= 0b1111; // We keep the last 4 bits only


  //Checksum integration
  frame[1] |= checksum; //  If a XOR of all the nibbles is equal to 0, the blinds will
  // consider the checksum ok.

  Serial.println(""); Serial.print("With checksum : ");
  for (byte i = 0; i < 7; i++) {
    if (frame[i] >> 4 == 0) {
      Serial.print("0");
    }
    Serial.print(frame[i],HEX); Serial.print(" ");
  }


  // Obfuscation: a XOR of all the bytes
  for (byte i = 1; i < 7; i++) {
    frame[i] ^= frame[i - 1];
  }

  Serial.println(""); Serial.print("Obfuscated    : ");
  for (byte i = 0; i < 7; i++) {
    if (frame[i] >> 4 == 0) {
      Serial.print("0");
    }
    Serial.print(frame[i],HEX); Serial.print(" ");
  }
  Serial.println("");
  Serial.print("Rolling Code  : "); Serial.println(Code);
  Serial.println("");
  Serial.print(" _EEPROM_address : "); Serial.println(_EEPROM_address);
  EEPROM.put(_EEPROM_address + 2 * _virtualRemoteNumber, ++Code); //  We store the value of the rolling code in the
  // EEPROM. It should take up to 2 adresses but the
  // Arduino function takes care of it.
  
#if defined(ESP8266) || defined(ESP32)
  EEPROM.commit();
#endif
}

void SomfySX1278RTS::sendCommandSomfy(byte sync) {
  if (sync == 2) { // Only with the first frame.
    //Wake-up pulse & Silence
    TRANSMIT_HIGH(_pinTx);
    delayMicroseconds(9415);
    TRANSMIT_LOW(_pinTx);
    delayMicroseconds(900U);
    // delay(89);
  }

  // Hardware sync: two sync for the first frame, seven for the following ones.
  for (int i = 0; i < sync; i++) {
    TRANSMIT_HIGH(_pinTx);
    delayMicroseconds(4 * SYMBOL);
    TRANSMIT_LOW(_pinTx);
    delayMicroseconds(4 * SYMBOL);
  }

  // Software sync
  TRANSMIT_HIGH(_pinTx);
  delayMicroseconds(4550);
  TRANSMIT_LOW(_pinTx);
  delayMicroseconds(SYMBOL);


  //Data: bits are sent one by one, starting with the MSB.
  for (byte i = 0; i < 56; i++) {
    if (((frame[i / 8] >> (7 - (i % 8))) & 1) == 1) {
      TRANSMIT_LOW(_pinTx);
      delayMicroseconds(SYMBOL);
      TRANSMIT_HIGH(_pinTx);
      delayMicroseconds(SYMBOL);
    }
    else {
      TRANSMIT_HIGH(_pinTx);
      delayMicroseconds(SYMBOL);
      TRANSMIT_LOW(_pinTx);
      delayMicroseconds(SYMBOL);
    }
  }

  TRANSMIT_LOW(_pinTx);
  delayMicroseconds(14570); // Inter-frame silence
}

void SomfySX1278RTS::sendSomfy(unsigned char virtualRemoteNumber, unsigned char actionCommand) {
  _virtualRemoteNumber = virtualRemoteNumber;
  _actionCommand = actionCommand;

  buildFrameSomfy();
    yield();   
  // noInterrupts();
  sendCommandSomfy(2);
  for (int i = 0; i < 2; i++) {
    sendCommandSomfy(7);
    yield();   
  }
  // interrupts();
}
