/** Tiny line console on UART0 for bring-up and screenshots. */
#pragma once

void console_start(void (*portal_cb)(void));
