/* Minimal linux/input.h for the Windows port: the evdev paths are compiled
 * but never opened here (headless CLI). */
#ifndef QEAF_WIN_LINUX_INPUT_H
#define QEAF_WIN_LINUX_INPUT_H
#include <stdint.h>
#include <sys/time.h>

struct input_event {
    struct timeval time;
    uint16_t type;
    uint16_t code;
    int32_t value;
};

#define EV_SYN 0x00
#define EV_KEY 0x01
#define EV_ABS 0x03

#define SYN_REPORT 0
#define ABS_X 0x00
#define ABS_Y 0x01
#define ABS_MT_POSITION_X 0x35
#define ABS_MT_POSITION_Y 0x36
#define ABS_MT_TRACKING_ID 0x39
#define BTN_TOUCH 0x14a

#define KEY_HOME 102
#define KEY_POWER 116
#define KEY_BACK 158

#endif
