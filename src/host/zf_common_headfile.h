#pragma once
#include <stdlib.h>
#include "zf_device_mt9v03x.h"

#define PI 3.14159265358979f
#define TCPWM_CH13_P00_3 13
#define func_limit_ab(x,a,b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))
void pwm_init(int pin, int frequency, int duty);
void pwm_set_duty(int pin, int duty);
