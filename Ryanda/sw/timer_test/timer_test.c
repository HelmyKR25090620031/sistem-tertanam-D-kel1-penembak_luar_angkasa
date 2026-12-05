/*
 * timer_test.c -- Uji periferal timer siklus (TUGAS HARDWARE: Periferal timer)
 *
 * Mengukur jumlah siklus clock antara dua vblank berurutan (= 1 frame VGA).
 * Hasil yang benar di board dan di simulasi: sekitar 420.000 siklus
 * (800 x 525 piksel, 1 piksel = 1 clock 25 MHz).
 *
 *   make sim APP=timer_test CHECK_TIMER=true FRAMES=3   -> simulasi + pemeriksaan otomatis
 *   make rv  APP=timer_test                             -> lalu Generate Bitstream, uji di board
 *
 * 7-segment menampilkan (siklus / 16) dalam heksa; harapan sekitar 0x668A (26250).
 * Di laptop (make pc APP=timer_test) angkanya hanya perkiraan dari jam PC.
 */
#include "hal.h"

int main(void)
{
    hal_init();

    wait_vsync();                       /* sinkron ke awal frame */
    uint32_t c1 = cycle_count();
    wait_vsync();                       /* tepat satu frame berikutnya */
    uint32_t c2 = cycle_count();
    uint32_t d  = c2 - c1;

    seg7_hex((uint16_t)(d >> 4));
    led_set(0x0001);

    fb_clear(COLOR_BLACK);
    fb_text(4, 4,  "TIMER SIKLUS - UJI", COLOR_WHITE);
    fb_text(4, 16, "SIKLUS PER FRAME:", COLOR_GRAY);
    fb_number(4, 24, (int)d, COLOR_YELLOW);
    fb_text(4, 36, "HARAPAN: SEKITAR 420000", COLOR_GRAY);
    fb_text(4, 46, "7-SEG = SIKLUS / 16", COLOR_GRAY);
    fb_text(4, 56, "(HEKSA, SEKITAR 668A)", COLOR_GRAY);

    for (;;)
        wait_vsync();
}
