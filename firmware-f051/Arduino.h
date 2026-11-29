#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
class String {
  public:
    String(const char * = "");
};
#define PROGMEM
#define F(x) x
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define F_CPU 48000000UL
extern "C" uint32_t micros(void);
