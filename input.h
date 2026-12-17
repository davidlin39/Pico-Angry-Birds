// input.h -- where the game gets aim, power and fire. The game only calls input_poll(),
// so it doesn't care whether they came from the slingshot or from serial.
#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    float angle_deg;  // aim angle above horizontal, ANGLE_MIN_DEG..ANGLE_MAX_DEG
    float power;      // pull strength, 0.0 .. 1.0
    bool  fire;       // true once each time the player fires
    bool  reset;      // true once each time a reset is asked for (rebuilds the level)
} slingshot_input_t;

void input_init(void);

// Grab the current input. Reading it clears the fire/reset flags.
void input_poll(slingshot_input_t *out);

// --- serial backend ---
// Handle one typed line (like "angle 45", "power 80" or "fire") and write a
// short reply into `reply` to print back.
void input_handle_line(const char *line, char *reply, size_t reply_len);

#endif
