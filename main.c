// main.c -- start here. Figures out which board this is, then runs the game on the VGA board.
// Both boards get flashed the same: GP28 grounded = slingshot (slingshot/sling_board.c takes over),
// GP28 open = VGA board. Core 0 does serial, game rules and drawing; core 1 does the physics.
//
// VGA board wiring:
//   GP16 -> VGA hsync, GP17 -> VGA vsync, GND -> VGA GND
//   GP18 -> 470 ohm -> green, GP19 -> 330 ohm -> green
//   GP20 -> 330 ohm -> blue,  GP21 -> 330 ohm -> red
//   GP0/GP1 (UART0) -> USB-serial adapter, 115200 baud
//   GP4/5/6/7 (SPI0 MISO/CS/SCK/MOSI) -> DAC, channel A -> speaker

#include "VGA/vga16_graphics_v3.h"
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/sync.h"
#include "hardware/clocks.h"

// The protothreads header defines globals, so it can only be included in one .c file.
#include "pt_cornell_rp2040_v1_4.h"

#include "game.h"
#include "input.h"
#include "render.h"
#include "slingshot/link.h"
#include "wifi.h"
#include "audio.h"

// The buffer the VGA library wants us to draw into this frame (it swaps every frame).
extern char *current_draw_buffer;

// ==================================================
// === core 0 <-> core 1 handshake
// ==================================================
static semaphore_t step_sem;            // core 0 releases it: "run one physics step"
static volatile bool step_done = true;  // core 1 sets it when the step has finished

#define CORE1_STACK_WORDS 2048          // 8 kB: the physics solver needs more than the default 2 kB
static uint32_t core1_stack[CORE1_STACK_WORDS];

static void core1_main(void) {
    while (1) {
        sem_acquire_blocking(&step_sem);
        game_physics();
        step_done = true;
    }
}

// ==================================================
// === serial command thread (commands are in input.c)
// ==================================================
static PT_THREAD (protothread_serial(struct pt *pt))
{
    PT_BEGIN(pt);
    PT_YIELD_usec(1000000);

    static char reply[pt_buffer_size];
    sprintf(pt_serial_out_buffer, "\r\nSlingshot game\r\n");
    serial_write;
    input_handle_line("help", reply, sizeof reply);
    strcpy(pt_serial_out_buffer, reply);
    serial_write;

    while (1) {
        sprintf(pt_serial_out_buffer, "> ");
        serial_write;
        serial_read;
        input_handle_line(pt_serial_in_buffer, reply, sizeof reply);
        if (reply[0]) {
            strcpy(pt_serial_out_buffer, reply);
            serial_write;
        }
    }
    PT_END(pt);
}

// ==================================================
// === game + draw thread (one iteration per VGA frame, 60 fps)
// ==================================================
static PT_THREAD (protothread_game(struct pt *pt))
{
    PT_BEGIN(pt);
    static slingshot_input_t in;

    while (1) {
        // Wait until the buffer we draw into is no longer being displayed
        PT_YIELD_UNTIL(pt, draw_start_signal());
        char *fb = current_draw_buffer;     // the library changes this pointer every frame

        if (step_done) {
            // Physics is idle: run the game rules, then start the next physics
            // step on core 1. It runs while we draw.
            input_poll(&in);
            game_begin_frame(&in);
            wifi_end_frame();               // vibration events -> slingshot
            step_done = false;
            sem_release(&step_sem);
        }
        // (if physics is still busy with the last step, just redraw: the game runs one frame slower)

        game_draw(fb);
        wifi_draw_overlay(fb);              // link status / warnings on top
    }
    PT_END(pt);
}

// ========================================
// === main
// ========================================
int main() {
    set_sys_clock_khz(150000, true);
    stdio_init_all();

    // Which board am I? (read before touching any VGA / audio hardware)
    gpio_init(ROLE_PIN);
    gpio_set_dir(ROLE_PIN, GPIO_IN);
    gpio_pull_up(ROLE_PIN);
    sleep_ms(1);
    if (gpio_get(ROLE_PIN) == 0) run_slingshot(core1_stack, sizeof core1_stack);   // never returns

    initVGA();
    wifi_init();       // has to come after initVGA: VGA grabs specific PIO state machines, Wi-Fi gets what's left
    input_init();
    audio_init();
    music_play(&song_happy);
    render_init();     // paints the scenery once (a fraction of a second)
    game_init();

    sem_init(&step_sem, 0, 1);
    multicore_reset_core1();
    multicore_launch_core1_with_stack(core1_main, core1_stack, sizeof core1_stack);

    pt_add_thread(protothread_serial);
    pt_add_thread(protothread_game);
    pt_schedule_start;
}
