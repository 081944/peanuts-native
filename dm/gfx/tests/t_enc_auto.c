// PEANUTS: unit tests for vka_enc_auto.h (adaptive command encoder hysteresis)
#include "../vk_android/vka_enc_auto.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    vka_enc_auto a = {0};

    // Light frames (like Romancing SaGa 2: ~350 draws, ~3.4 ms) keep encoder off indefinitely.
    for (int i = 0; i < 300; i++) {
        assert(vka_enc_auto_step(&a, 350, 3400000ull) == 0);
        assert(a.on == 0);
    }

    // Brief spike (e.g. 2 heavy frames during pipeline compile) must not flip encoder on.
    assert(vka_enc_auto_step(&a, 1800, 12000000ull) == 0);
    assert(vka_enc_auto_step(&a, 1800, 12000000ull) == 0);
    assert(a.on == 0);
    assert(vka_enc_auto_step(&a, 350, 3400000ull) == 0);
    assert(a.on == 0);

    // Sustained burst (>= 1500 draws or >= 10 ms) flips encoder on in 3 frames.
    assert(vka_enc_auto_step(&a, 2000, 8000000ull) == 0);
    assert(vka_enc_auto_step(&a, 2000, 8000000ull) == 0);
    assert(vka_enc_auto_step(&a, 2000, 8000000ull) == 1);
    assert(a.on == 1);

    // Brief light dip (e.g. 30 frames) must not turn encoder off.
    for (int i = 0; i < 30; i++) {
        assert(vka_enc_auto_step(&a, 200, 2000000ull) == 0);
        assert(a.on == 1);
    }
    // One medium frame resets the off-counter.
    assert(vka_enc_auto_step(&a, 600, 4000000ull) == 0);
    assert(a.on == 1);

    // 60 consecutive light frames turn encoder off.
    for (int i = 0; i < 59; i++) {
        assert(vka_enc_auto_step(&a, 400, 3500000ull) == 0);
        assert(a.on == 1);
    }
    assert(vka_enc_auto_step(&a, 400, 3500000ull) == 1);
    assert(a.on == 0);

    // Moderate heavy frames (>= 800 draws or >= 6 ms) flip encoder on in 8 frames.
    for (int i = 0; i < 7; i++) {
        assert(vka_enc_auto_step(&a, 850, 5000000ull) == 0);
        assert(a.on == 0);
    }
    assert(vka_enc_auto_step(&a, 850, 5000000ull) == 1);
    assert(a.on == 1);

    printf("t_enc_auto: all checks passed\n");
    return 0;
}
