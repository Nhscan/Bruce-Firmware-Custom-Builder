// Generated from the Flipper IRDB (GPL-3.0). See THIRD_PARTY.md.
// Power/volume/channel/navigation codes for popular TVs and projectors.
#pragma once
#include <stdint.h>

enum IrSlot : uint8_t {
    IRSLOT_POWER = 0,
    IRSLOT_POWER_ON = 1,
    IRSLOT_POWER_OFF = 2,
    IRSLOT_UP = 3,
    IRSLOT_DOWN = 4,
    IRSLOT_LEFT = 5,
    IRSLOT_RIGHT = 6,
    IRSLOT_OK = 7,
    IRSLOT_BACK = 8,
    IRSLOT_HOME = 9,
    IRSLOT_MENU = 10,
    IRSLOT_INPUT = 11,
    IRSLOT_VOL_UP = 12,
    IRSLOT_VOL_DN = 13,
    IRSLOT_MUTE = 14,
    IRSLOT_CH_NEXT = 15,
    IRSLOT_CH_PREV = 16,
    IRSLOT_COUNT
};

struct IrRemoteButton {
    uint8_t slot;
    const char *protocol;
    uint32_t address;
    uint32_t command;
};

struct IrRemoteDef {
    const char *name;
    const char *category;
    const IrRemoteButton *buttons;
    uint8_t count;
};

static const IrRemoteButton ir_samsung_tv_buttons[] = {
    {IRSLOT_POWER, "Samsung32", 0x07000000, 0x02000000},
    {IRSLOT_UP, "Samsung32", 0x07000000, 0x60000000},
    {IRSLOT_DOWN, "Samsung32", 0x07000000, 0x61000000},
    {IRSLOT_LEFT, "Samsung32", 0x07000000, 0x65000000},
    {IRSLOT_RIGHT, "Samsung32", 0x07000000, 0x62000000},
    {IRSLOT_OK, "Samsung32", 0x07000000, 0x68000000},
    {IRSLOT_BACK, "Samsung32", 0x07000000, 0x58000000},
    {IRSLOT_HOME, "Samsung32", 0x07000000, 0x79000000},
    {IRSLOT_MENU, "Samsung32", 0x07000000, 0x1A000000},
    {IRSLOT_INPUT, "Samsung32", 0x07000000, 0x01000000},
    {IRSLOT_VOL_UP, "Samsung32", 0x07000000, 0x07000000},
    {IRSLOT_VOL_DN, "Samsung32", 0x07000000, 0x0B000000},
    {IRSLOT_MUTE, "Samsung32", 0x07000000, 0x0F000000},
    {IRSLOT_CH_NEXT, "Samsung32", 0x07000000, 0x10000000},
    {IRSLOT_CH_PREV, "Samsung32", 0x07000000, 0x11000000},
};

static const IrRemoteButton ir_lg_tv_buttons[] = {
    {IRSLOT_POWER, "NEC", 0x04000000, 0x08000000},
    {IRSLOT_UP, "NEC", 0x04000000, 0x40000000},
    {IRSLOT_DOWN, "NEC", 0x04000000, 0x41000000},
    {IRSLOT_LEFT, "NEC", 0x04000000, 0x07000000},
    {IRSLOT_RIGHT, "NEC", 0x04000000, 0x06000000},
    {IRSLOT_OK, "NEC", 0x04000000, 0x44000000},
    {IRSLOT_BACK, "NEC", 0x04000000, 0x28000000},
    {IRSLOT_HOME, "NEC", 0x04000000, 0x7C000000},
    {IRSLOT_INPUT, "NEC", 0x04000000, 0x0B000000},
    {IRSLOT_VOL_UP, "NEC", 0x04000000, 0x02000000},
    {IRSLOT_VOL_DN, "NEC", 0x04000000, 0x03000000},
    {IRSLOT_MUTE, "NEC", 0x04000000, 0x09000000},
    {IRSLOT_CH_NEXT, "NEC", 0x04000000, 0x00000000},
    {IRSLOT_CH_PREV, "NEC", 0x04000000, 0x01000000},
};

static const IrRemoteButton ir_sony_tv_buttons[] = {
    {IRSLOT_POWER, "SIRC", 0x01000000, 0x15000000},
    {IRSLOT_UP, "SIRC", 0x01000000, 0x74000000},
    {IRSLOT_DOWN, "SIRC", 0x01000000, 0x75000000},
    {IRSLOT_LEFT, "SIRC", 0x01000000, 0x34000000},
    {IRSLOT_RIGHT, "SIRC", 0x01000000, 0x33000000},
    {IRSLOT_OK, "SIRC", 0x01000000, 0x65000000},
    {IRSLOT_BACK, "SIRC15", 0x97000000, 0x23000000},
    {IRSLOT_INPUT, "SIRC", 0x01000000, 0x25000000},
    {IRSLOT_VOL_UP, "SIRC", 0x01000000, 0x12000000},
    {IRSLOT_VOL_DN, "SIRC", 0x01000000, 0x13000000},
    {IRSLOT_MUTE, "SIRC", 0x01000000, 0x14000000},
};

static const IrRemoteButton ir_vizio_tv_buttons[] = {
    {IRSLOT_POWER, "NEC", 0x04000000, 0x08000000},
    {IRSLOT_UP, "NEC", 0x04000000, 0x45000000},
    {IRSLOT_DOWN, "NEC", 0x04000000, 0x46000000},
    {IRSLOT_LEFT, "NEC", 0x04000000, 0x47000000},
    {IRSLOT_RIGHT, "NEC", 0x04000000, 0x48000000},
    {IRSLOT_OK, "NEC", 0x04000000, 0x44000000},
    {IRSLOT_BACK, "NEC", 0x04000000, 0x4A000000},
    {IRSLOT_HOME, "NEC", 0x04000000, 0x2D000000},
    {IRSLOT_MENU, "NEC", 0x04000000, 0x4F000000},
    {IRSLOT_INPUT, "NEC", 0x04000000, 0x2F000000},
    {IRSLOT_VOL_UP, "NEC", 0x04000000, 0x02000000},
    {IRSLOT_VOL_DN, "NEC", 0x04000000, 0x03000000},
    {IRSLOT_MUTE, "NEC", 0x04000000, 0x09000000},
    {IRSLOT_CH_NEXT, "NEC", 0x04000000, 0x00000000},
    {IRSLOT_CH_PREV, "NEC", 0x04000000, 0x01000000},
};

static const IrRemoteButton ir_tcl_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0xEAC70000, 0x17E80000},
    {IRSLOT_UP, "NECext", 0xEAC70000, 0x19E60000},
    {IRSLOT_DOWN, "NECext", 0xEAC70000, 0x33CC0000},
    {IRSLOT_LEFT, "NECext", 0xEAC70000, 0x1EE10000},
    {IRSLOT_RIGHT, "NECext", 0xEAC70000, 0x2DD20000},
    {IRSLOT_OK, "NECext", 0xEAC70000, 0x2AD50000},
    {IRSLOT_BACK, "NECext", 0xEAC70000, 0x66990000},
    {IRSLOT_HOME, "NECext", 0xEAC70000, 0x03FC0000},
    {IRSLOT_VOL_UP, "NECext", 0xEAC70000, 0x0FF00000},
    {IRSLOT_VOL_DN, "NECext", 0xEAC70000, 0x10EF0000},
};

static const IrRemoteButton ir_hisense_tv_buttons[] = {
    {IRSLOT_POWER, "NEC", 0x04000000, 0x08000000},
    {IRSLOT_UP, "NEC", 0x04000000, 0x56000000},
    {IRSLOT_DOWN, "NEC", 0x04000000, 0x57000000},
    {IRSLOT_LEFT, "NEC", 0x04000000, 0x58000000},
    {IRSLOT_RIGHT, "NEC", 0x04000000, 0x59000000},
    {IRSLOT_OK, "NEC", 0x04000000, 0x5A000000},
    {IRSLOT_BACK, "NEC", 0x04000000, 0x04000000},
    {IRSLOT_HOME, "NEC", 0x04000000, 0x4A000000},
    {IRSLOT_MENU, "NEC", 0x04000000, 0xE4000000},
    {IRSLOT_INPUT, "NEC", 0x04000000, 0x0B000000},
    {IRSLOT_VOL_UP, "NEC", 0x04000000, 0x02000000},
    {IRSLOT_VOL_DN, "NEC", 0x04000000, 0x03000000},
    {IRSLOT_MUTE, "NEC", 0x04000000, 0x09000000},
    {IRSLOT_CH_NEXT, "NEC", 0x04000000, 0x00000000},
    {IRSLOT_CH_PREV, "NEC", 0x04000000, 0x01000000},
};

static const IrRemoteButton ir_panasonic_tv_buttons[] = {
    {IRSLOT_POWER, "Kaseikyo", 0x80022000, 0xD0030000},
    {IRSLOT_UP, "Kaseikyo", 0x80022001, 0xA0000000},
    {IRSLOT_LEFT, "Kaseikyo", 0x80022001, 0xE0000000},
    {IRSLOT_RIGHT, "Kaseikyo", 0x80022001, 0xF0000000},
    {IRSLOT_MENU, "Kaseikyo", 0x80022001, 0x20010000},
    {IRSLOT_VOL_UP, "Kaseikyo", 0x80022000, 0x00020000},
    {IRSLOT_VOL_DN, "Kaseikyo", 0x80022000, 0x10020000},
};

static const IrRemoteButton ir_philips_tv_buttons[] = {
    {IRSLOT_UP, "RC6", 0x00000000, 0x58000000},
    {IRSLOT_DOWN, "RC6", 0x00000000, 0x59000000},
    {IRSLOT_LEFT, "RC6", 0x00000000, 0x5A000000},
    {IRSLOT_RIGHT, "RC6", 0x00000000, 0x5B000000},
    {IRSLOT_OK, "RC6", 0x00000000, 0x5C000000},
    {IRSLOT_BACK, "RC6", 0x00000000, 0x0A000000},
    {IRSLOT_HOME, "RC6", 0x00000000, 0x54000000},
    {IRSLOT_INPUT, "RC6", 0x00000000, 0x38000000},
    {IRSLOT_VOL_UP, "RC6", 0x00000000, 0x10000000},
    {IRSLOT_VOL_DN, "RC6", 0x00000000, 0x11000000},
    {IRSLOT_MUTE, "RC6", 0x00000000, 0x0D000000},
};

static const IrRemoteButton ir_toshiba_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x027D0000, 0x46B90000},
    {IRSLOT_UP, "NECext", 0x027D0000, 0x48B70000},
    {IRSLOT_DOWN, "NECext", 0x027D0000, 0x4DB20000},
    {IRSLOT_LEFT, "NECext", 0x027D0000, 0x4EB10000},
    {IRSLOT_RIGHT, "NECext", 0x027D0000, 0x49B60000},
    {IRSLOT_OK, "NECext", 0x027D0000, 0x4AB50000},
    {IRSLOT_BACK, "NECext", 0x027D0000, 0x0DF20000},
    {IRSLOT_HOME, "NECext", 0x027D0000, 0x9F600000},
    {IRSLOT_MENU, "NECext", 0x027D0000, 0x45BA0000},
    {IRSLOT_VOL_UP, "NECext", 0x027D0000, 0x0CF30000},
    {IRSLOT_VOL_DN, "NECext", 0x027D0000, 0x19E60000},
    {IRSLOT_MUTE, "NECext", 0x027D0000, 0x4CB30000},
    {IRSLOT_CH_NEXT, "NECext", 0x027D0000, 0x0FF00000},
    {IRSLOT_CH_PREV, "NECext", 0x027D0000, 0x5AA50000},
};

static const IrRemoteButton ir_insignia_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x86050000, 0x0FF00000},
    {IRSLOT_UP, "NECext", 0x86050000, 0x42BD0000},
    {IRSLOT_DOWN, "NECext", 0x86050000, 0x43BC0000},
    {IRSLOT_LEFT, "NECext", 0x86050000, 0x16E90000},
    {IRSLOT_RIGHT, "NECext", 0x86050000, 0x15EA0000},
    {IRSLOT_OK, "NECext", 0x86050000, 0x18E70000},
    {IRSLOT_BACK, "NECext", 0x86050000, 0x1BE40000},
    {IRSLOT_MENU, "NECext", 0x86050000, 0x14EB0000},
    {IRSLOT_INPUT, "NECext", 0x86050000, 0x1DE20000},
    {IRSLOT_VOL_UP, "NECext", 0x86050000, 0x0CF30000},
    {IRSLOT_VOL_DN, "NECext", 0x86050000, 0x0DF20000},
    {IRSLOT_MUTE, "NECext", 0x86050000, 0x0EF10000},
    {IRSLOT_CH_NEXT, "NECext", 0x86050000, 0x0AF50000},
    {IRSLOT_CH_PREV, "NECext", 0x86050000, 0x0BF40000},
};

static const IrRemoteButton ir_sharp_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x007F0000, 0x0AF50000},
    {IRSLOT_UP, "NECext", 0x007F0000, 0x5EA10000},
    {IRSLOT_DOWN, "NECext", 0x007F0000, 0x56A90000},
    {IRSLOT_LEFT, "NECext", 0x007F0000, 0x5BA40000},
    {IRSLOT_RIGHT, "NECext", 0x007F0000, 0x58A70000},
    {IRSLOT_OK, "NECext", 0x007F0000, 0x5AA50000},
    {IRSLOT_BACK, "NECext", 0x007F0000, 0x4EB10000},
    {IRSLOT_MENU, "NECext", 0x007F0000, 0x57A80000},
    {IRSLOT_INPUT, "NECext", 0x007F0000, 0x53AC0000},
    {IRSLOT_VOL_UP, "NECext", 0x007F0000, 0x1EE10000},
    {IRSLOT_VOL_DN, "NECext", 0x007F0000, 0x5FA00000},
    {IRSLOT_MUTE, "NECext", 0x007F0000, 0x50AF0000},
};

static const IrRemoteButton ir_westinghouse_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x027D0000, 0x46B90000},
    {IRSLOT_UP, "NECext", 0x027D0000, 0x48B70000},
    {IRSLOT_OK, "NECext", 0x027D0000, 0x4AB50000},
    {IRSLOT_BACK, "NECext", 0x027D0000, 0x0DF20000},
    {IRSLOT_MENU, "NECext", 0x027D0000, 0x45BA0000},
    {IRSLOT_INPUT, "NECext", 0x027D0000, 0x4BB40000},
    {IRSLOT_VOL_UP, "NECext", 0x027D0000, 0x0CF30000},
    {IRSLOT_VOL_DN, "NECext", 0x027D0000, 0x19E60000},
    {IRSLOT_MUTE, "NECext", 0x027D0000, 0x4CB30000},
    {IRSLOT_CH_NEXT, "NECext", 0x027D0000, 0x0FF00000},
    {IRSLOT_CH_PREV, "NECext", 0x027D0000, 0x5AA50000},
};

static const IrRemoteButton ir_onn_roku_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0xEAC70000, 0x17E80000},
    {IRSLOT_UP, "NECext", 0xEAC70000, 0x19E60000},
    {IRSLOT_DOWN, "NECext", 0xEAC70000, 0x33CC0000},
    {IRSLOT_LEFT, "NECext", 0xEAC70000, 0x1EE10000},
    {IRSLOT_RIGHT, "NECext", 0xEAC70000, 0x2DD20000},
    {IRSLOT_OK, "NECext", 0xEAC70000, 0x2AD50000},
    {IRSLOT_BACK, "NECext", 0xEAC70000, 0x66990000},
    {IRSLOT_MENU, "NECext", 0xEAC70000, 0x03FC0000},
    {IRSLOT_VOL_UP, "NECext", 0xEAC70000, 0x0FF00000},
    {IRSLOT_VOL_DN, "NECext", 0xEAC70000, 0x10EF0000},
    {IRSLOT_MUTE, "NECext", 0xEAC70000, 0x20DF0000},
};

static const IrRemoteButton ir_amazon_fire_tv_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x027D0000, 0x46B90000},
    {IRSLOT_UP, "NECext", 0x027D0000, 0x48B70000},
    {IRSLOT_DOWN, "NECext", 0x027D0000, 0x4DB20000},
    {IRSLOT_LEFT, "NECext", 0x027D0000, 0x4EB10000},
    {IRSLOT_RIGHT, "NECext", 0x027D0000, 0x49B60000},
    {IRSLOT_OK, "NECext", 0x027D0000, 0x4AB50000},
    {IRSLOT_BACK, "NECext", 0x027D0000, 0x0DF20000},
    {IRSLOT_HOME, "NECext", 0x027D0000, 0x9F600000},
    {IRSLOT_MENU, "NECext", 0x027D0000, 0x45BA0000},
    {IRSLOT_VOL_UP, "NECext", 0x027D0000, 0x0CF30000},
    {IRSLOT_VOL_DN, "NECext", 0x027D0000, 0x19E60000},
    {IRSLOT_MUTE, "NECext", 0x027D0000, 0x4CB30000},
    {IRSLOT_CH_NEXT, "NECext", 0x027D0000, 0x0FF00000},
    {IRSLOT_CH_PREV, "NECext", 0x027D0000, 0x5AA50000},
};

static const IrRemoteButton ir_epson_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x83550000, 0x906F0000},
    {IRSLOT_UP, "NECext", 0x83550000, 0xB04F0000},
    {IRSLOT_DOWN, "NECext", 0x83550000, 0xB24D0000},
    {IRSLOT_LEFT, "NECext", 0x83550000, 0xB34C0000},
    {IRSLOT_RIGHT, "NECext", 0x83550000, 0xB14E0000},
    {IRSLOT_OK, "NECext", 0x83550000, 0x857A0000},
    {IRSLOT_HOME, "NECext", 0x83550000, 0x956A0000},
    {IRSLOT_MENU, "NECext", 0x83550000, 0x9A650000},
    {IRSLOT_VOL_UP, "NECext", 0x83550000, 0x98670000},
};

static const IrRemoteButton ir_benq_projector_buttons[] = {
    {IRSLOT_POWER_ON, "NECext", 0x00300000, 0x4FB00000},
    {IRSLOT_POWER_OFF, "NECext", 0x00300000, 0x4EB10000},
    {IRSLOT_UP, "NECext", 0x00300000, 0x0BF40000},
    {IRSLOT_DOWN, "NECext", 0x00300000, 0x0CF30000},
    {IRSLOT_LEFT, "NECext", 0x00300000, 0x0DF20000},
    {IRSLOT_RIGHT, "NECext", 0x00300000, 0x0EF10000},
    {IRSLOT_OK, "NECext", 0x00300000, 0x15EA0000},
    {IRSLOT_BACK, "NECext", 0x00300000, 0x857A0000},
    {IRSLOT_MENU, "NECext", 0x00300000, 0x0FF00000},
    {IRSLOT_INPUT, "NECext", 0x00300000, 0x04FB0000},
    {IRSLOT_VOL_UP, "NECext", 0x00300000, 0x827D0000},
    {IRSLOT_VOL_DN, "NECext", 0x00300000, 0x837C0000},
    {IRSLOT_MUTE, "NECext", 0x00300000, 0x14EB0000},
};

static const IrRemoteButton ir_optoma_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x4F500000, 0x02FD0000},
    {IRSLOT_UP, "NECext", 0x4F500000, 0x13EC0000},
    {IRSLOT_DOWN, "NECext", 0x4F500000, 0x14EB0000},
    {IRSLOT_LEFT, "NECext", 0x4F500000, 0x16E90000},
    {IRSLOT_RIGHT, "NECext", 0x4F500000, 0x15EA0000},
    {IRSLOT_OK, "NECext", 0x4F500000, 0x17E80000},
    {IRSLOT_MENU, "NECext", 0x4F500000, 0x11EE0000},
    {IRSLOT_VOL_UP, "NECext", 0x4F500000, 0x07F80000},
    {IRSLOT_VOL_DN, "NECext", 0x4F500000, 0x0AF50000},
};

static const IrRemoteButton ir_viewsonic_projector_buttons[] = {
    {IRSLOT_POWER_ON, "NECext", 0x83F40000, 0x4FB00000},
    {IRSLOT_POWER_OFF, "NECext", 0x83F40000, 0x4EB10000},
    {IRSLOT_UP, "NECext", 0x83F40000, 0x0BF40000},
    {IRSLOT_DOWN, "NECext", 0x83F40000, 0x0CF30000},
    {IRSLOT_LEFT, "NECext", 0x83F40000, 0x0EF10000},
    {IRSLOT_RIGHT, "NECext", 0x83F40000, 0x0FF00000},
    {IRSLOT_OK, "NECext", 0x83F40000, 0x15EA0000},
    {IRSLOT_BACK, "NECext", 0x83F40000, 0x28D70000},
    {IRSLOT_MENU, "NECext", 0x83F40000, 0x30CF0000},
    {IRSLOT_INPUT, "NECext", 0x83F40000, 0x58A70000},
    {IRSLOT_VOL_UP, "NECext", 0x83F40000, 0x827D0000},
    {IRSLOT_MUTE, "NECext", 0x83F40000, 0x14EB0000},
};

static const IrRemoteButton ir_acer_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x08130000, 0x87780000},
    {IRSLOT_UP, "NECext", 0x08130000, 0x827D0000},
    {IRSLOT_DOWN, "NECext", 0x08130000, 0x857A0000},
    {IRSLOT_LEFT, "NECext", 0x08130000, 0x837C0000},
    {IRSLOT_RIGHT, "NECext", 0x08130000, 0x817E0000},
    {IRSLOT_MENU, "NECext", 0x08130000, 0x3BC40000},
    {IRSLOT_INPUT, "NECext", 0x08130000, 0x8C730000},
};

static const IrRemoteButton ir_dell_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x4F500000, 0x02FD0000},
    {IRSLOT_UP, "NECext", 0x4F500000, 0x13EC0000},
    {IRSLOT_DOWN, "NECext", 0x4F500000, 0x14EB0000},
    {IRSLOT_OK, "NECext", 0x4F500000, 0x17E80000},
    {IRSLOT_INPUT, "NECext", 0x4F500000, 0x04FB0000},
    {IRSLOT_VOL_UP, "NECext", 0x4F500000, 0x08F70000},
    {IRSLOT_MUTE, "NECext", 0x4F500000, 0x0FF00000},
};

static const IrRemoteButton ir_sony_projector_buttons[] = {
    {IRSLOT_POWER, "SIRC15", 0x54000000, 0x2F000000},
    {IRSLOT_POWER_ON, "SIRC15", 0x54000000, 0x2E000000},
    {IRSLOT_UP, "SIRC15", 0x54000000, 0x35000000},
    {IRSLOT_DOWN, "SIRC15", 0x54000000, 0x36000000},
    {IRSLOT_LEFT, "SIRC15", 0x54000000, 0x34000000},
    {IRSLOT_RIGHT, "SIRC15", 0x54000000, 0x33000000},
    {IRSLOT_OK, "SIRC15", 0x54000000, 0x5A000000},
    {IRSLOT_BACK, "SIRC20", 0xFA040000, 0x6F000000},
    {IRSLOT_MENU, "SIRC15", 0x54000000, 0x29000000},
    {IRSLOT_VOL_UP, "SIRC15", 0x54000000, 0x12000000},
    {IRSLOT_VOL_DN, "SIRC15", 0x54000000, 0x13000000},
};

static const IrRemoteButton ir_lg_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x040F0000, 0xAD520000},
    {IRSLOT_UP, "NECext", 0x040F0000, 0x40BF0000},
    {IRSLOT_DOWN, "NECext", 0x040F0000, 0x41BE0000},
    {IRSLOT_LEFT, "NECext", 0x040F0000, 0x07F80000},
    {IRSLOT_RIGHT, "NECext", 0x040F0000, 0x06F90000},
    {IRSLOT_OK, "NECext", 0x040F0000, 0x44BB0000},
    {IRSLOT_BACK, "NECext", 0x040F0000, 0x28D70000},
    {IRSLOT_MENU, "NECext", 0x040F0000, 0x43BC0000},
    {IRSLOT_INPUT, "NECext", 0x040F0000, 0xEF100000},
    {IRSLOT_VOL_UP, "NECext", 0x040F0000, 0x02FD0000},
    {IRSLOT_VOL_DN, "NECext", 0x040F0000, 0x03FC0000},
    {IRSLOT_MUTE, "NECext", 0x040F0000, 0x09F60000},
    {IRSLOT_CH_NEXT, "NECext", 0x040F0000, 0x00FF0000},
    {IRSLOT_CH_PREV, "NECext", 0x040F0000, 0x01FE0000},
};

static const IrRemoteButton ir_samsung_projector_buttons[] = {
    {IRSLOT_POWER, "Samsung32", 0x07000000, 0x02000000},
    {IRSLOT_UP, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_DOWN, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_LEFT, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_RIGHT, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_OK, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_HOME, "Samsung32", 0x07000000, 0xD1000000},
    {IRSLOT_MUTE, "Samsung32", 0x07000000, 0xD1000000},
};

static const IrRemoteButton ir_nebula_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x80190000, 0x10EF0000},
    {IRSLOT_UP, "NECext", 0x80190000, 0x17E80000},
    {IRSLOT_DOWN, "NECext", 0x80190000, 0x16E90000},
    {IRSLOT_LEFT, "NECext", 0x80190000, 0x4FB00000},
    {IRSLOT_RIGHT, "NECext", 0x80190000, 0x51AE0000},
    {IRSLOT_OK, "NECext", 0x80190000, 0x50AF0000},
    {IRSLOT_BACK, "NECext", 0x80190000, 0x18E70000},
    {IRSLOT_HOME, "NECext", 0x80190000, 0x19E60000},
    {IRSLOT_VOL_UP, "NECext", 0x80190000, 0x1CE30000},
};

static const IrRemoteButton ir_vivitek_projector_buttons[] = {
    {IRSLOT_POWER, "NEC", 0x31000000, 0x90000000},
    {IRSLOT_POWER_OFF, "NEC", 0x31000000, 0x91000000},
    {IRSLOT_UP, "NEC", 0x31000000, 0xC1000000},
    {IRSLOT_DOWN, "NEC", 0x31000000, 0xC2000000},
    {IRSLOT_LEFT, "NEC", 0x31000000, 0xC3000000},
    {IRSLOT_RIGHT, "NEC", 0x31000000, 0xC4000000},
    {IRSLOT_OK, "NEC", 0x31000000, 0xC5000000},
    {IRSLOT_BACK, "NEC", 0x31000000, 0xCD000000},
    {IRSLOT_MENU, "NEC", 0x31000000, 0x87000000},
    {IRSLOT_INPUT, "NEC", 0x31000000, 0x7A000000},
    {IRSLOT_VOL_UP, "NEC", 0x31000000, 0xD0000000},
    {IRSLOT_MUTE, "NEC", 0x31000000, 0x89000000},
};

static const IrRemoteButton ir_rca_projector_buttons[] = {
    {IRSLOT_POWER, "NECext", 0x86050000, 0x0FF00000},
    {IRSLOT_UP, "NECext", 0x86050000, 0x42BD0000},
    {IRSLOT_DOWN, "NECext", 0x86050000, 0x43BC0000},
    {IRSLOT_LEFT, "NECext", 0x86050000, 0x16E90000},
    {IRSLOT_RIGHT, "NECext", 0x86050000, 0x15EA0000},
    {IRSLOT_OK, "NECext", 0x86050000, 0x18E70000},
    {IRSLOT_BACK, "NECext", 0x86050000, 0x10EF0000},
    {IRSLOT_MENU, "NECext", 0x86050000, 0x14EB0000},
    {IRSLOT_INPUT, "NECext", 0x86050000, 0x1DE20000},
    {IRSLOT_VOL_UP, "NECext", 0x86050000, 0x0CF30000},
    {IRSLOT_VOL_DN, "NECext", 0x86050000, 0x0DF20000},
    {IRSLOT_MUTE, "NECext", 0x86050000, 0x0EF10000},
    {IRSLOT_CH_NEXT, "NECext", 0x86050000, 0x0AF50000},
    {IRSLOT_CH_PREV, "NECext", 0x86050000, 0x0BF40000},
};

static const IrRemoteButton ir_generic_projector_buttons[] = {
    {IRSLOT_POWER, "NEC", 0x00000000, 0xA8000000},
    {IRSLOT_UP, "NEC", 0x00000000, 0x95000000},
    {IRSLOT_DOWN, "NEC", 0x00000000, 0x9A000000},
    {IRSLOT_LEFT, "NEC", 0x00000000, 0x9B000000},
    {IRSLOT_RIGHT, "NEC", 0x00000000, 0x99000000},
    {IRSLOT_OK, "NEC", 0x00000000, 0x9E000000},
    {IRSLOT_BACK, "NEC", 0x00000000, 0xA4000000},
    {IRSLOT_MENU, "NEC", 0x00000000, 0x91000000},
    {IRSLOT_INPUT, "NEC", 0x00000000, 0x97000000},
    {IRSLOT_VOL_UP, "NEC", 0x00000000, 0x8C000000},
    {IRSLOT_MUTE, "NEC", 0x00000000, 0x88000000},
};

static const IrRemoteDef ir_remotes[] = {
    {"Samsung TV", "TV", ir_samsung_tv_buttons, 15},
    {"LG TV", "TV", ir_lg_tv_buttons, 14},
    {"Sony TV", "TV", ir_sony_tv_buttons, 11},
    {"Vizio TV", "TV", ir_vizio_tv_buttons, 15},
    {"TCL TV", "TV", ir_tcl_tv_buttons, 10},
    {"Hisense TV", "TV", ir_hisense_tv_buttons, 15},
    {"Panasonic TV", "TV", ir_panasonic_tv_buttons, 7},
    {"Philips TV", "TV", ir_philips_tv_buttons, 11},
    {"Toshiba TV", "TV", ir_toshiba_tv_buttons, 14},
    {"Insignia TV", "TV", ir_insignia_tv_buttons, 14},
    {"Sharp TV", "TV", ir_sharp_tv_buttons, 12},
    {"Westinghouse TV", "TV", ir_westinghouse_tv_buttons, 11},
    {"Onn / Roku TV", "TV", ir_onn_roku_tv_buttons, 11},
    {"Amazon Fire TV", "TV", ir_amazon_fire_tv_buttons, 14},
    {"Epson Projector", "Projector", ir_epson_projector_buttons, 9},
    {"BenQ Projector", "Projector", ir_benq_projector_buttons, 13},
    {"Optoma Projector", "Projector", ir_optoma_projector_buttons, 9},
    {"ViewSonic Projector", "Projector", ir_viewsonic_projector_buttons, 12},
    {"Acer Projector", "Projector", ir_acer_projector_buttons, 7},
    {"Dell Projector", "Projector", ir_dell_projector_buttons, 7},
    {"Sony Projector", "Projector", ir_sony_projector_buttons, 11},
    {"LG Projector", "Projector", ir_lg_projector_buttons, 14},
    {"Samsung Projector", "Projector", ir_samsung_projector_buttons, 8},
    {"Nebula Projector", "Projector", ir_nebula_projector_buttons, 9},
    {"Vivitek Projector", "Projector", ir_vivitek_projector_buttons, 12},
    {"RCA Projector", "Projector", ir_rca_projector_buttons, 14},
    {"Generic Projector", "Projector", ir_generic_projector_buttons, 11},
};
static const uint8_t ir_remotes_count = sizeof(ir_remotes) / sizeof(ir_remotes[0]);
