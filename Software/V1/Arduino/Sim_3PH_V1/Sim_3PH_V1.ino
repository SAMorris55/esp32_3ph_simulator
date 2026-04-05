// 3 phase simulator using ESP32, Version 1, 4/4/26

#include <Arduino.h>
#include "driver/mcpwm_prelude.h"
#include "driver/gptimer.h"

#define PWM_FREQ        40000
#define TIMER_RES_HZ    10000000

#define SINE_FREQ       400
#define SINE_SAMPLES    96

#define PHASE_A_PIN     25
#define PHASE_B_PIN     26
#define PHASE_C_PIN     27

// MCPWM
mcpwm_timer_handle_t timer;
mcpwm_oper_handle_t operA, operB, operC;
mcpwm_cmpr_handle_t cmpA, cmpB, cmpC;
mcpwm_gen_handle_t genA, genB, genC;

// GPTimer
gptimer_handle_t gptimer = NULL;

// Sine table
uint16_t sineTable[SINE_SAMPLES];
volatile uint16_t idx = 0;

bool IRAM_ATTR onTimer(gptimer_handle_t timer,
                       const gptimer_alarm_event_data_t *edata,
                       void *user_ctx)
{
    uint16_t iA = idx;
    uint16_t iB = (idx + SINE_SAMPLES / 3) % SINE_SAMPLES;
    uint16_t iC = (idx + 2 * SINE_SAMPLES / 3) % SINE_SAMPLES;

    mcpwm_comparator_set_compare_value(cmpA, sineTable[iA]);
    mcpwm_comparator_set_compare_value(cmpB, sineTable[iB]);
    mcpwm_comparator_set_compare_value(cmpC, sineTable[iC]);

    idx++;
    if (idx >= SINE_SAMPLES) idx = 0;

    return true;
}

void setup()
{
    Serial.begin(115200);

    // Build sine table scaled to PWM period (250 ticks)
    for (int i = 0; i < SINE_SAMPLES; i++) {
        float s = (sinf(2 * PI * i / SINE_SAMPLES) + 1.0f) * 0.5f;
        sineTable[i] = (uint16_t)(s * 250.0f);
    }

    // MCPWM TIMER
    mcpwm_timer_config_t tcfg = {};
    tcfg.group_id = 0;
    tcfg.clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT;
    tcfg.resolution_hz = TIMER_RES_HZ;
    tcfg.period_ticks = 250; // 40 kHz carrier
    tcfg.count_mode = MCPWM_TIMER_COUNT_MODE_UP;

    mcpwm_new_timer(&tcfg, &timer);

    // 3 OPERATORS
    mcpwm_operator_config_t ocfg = {};
    ocfg.group_id = 0;

    mcpwm_new_operator(&ocfg, &operA);
    mcpwm_new_operator(&ocfg, &operB);
    mcpwm_new_operator(&ocfg, &operC);

    mcpwm_operator_connect_timer(operA, timer);
    mcpwm_operator_connect_timer(operB, timer);
    mcpwm_operator_connect_timer(operC, timer);

    // COMPARATORS
    mcpwm_comparator_config_t ccfg = {};
    ccfg.flags.update_cmp_on_tez = true;

    mcpwm_new_comparator(operA, &ccfg, &cmpA);
    mcpwm_new_comparator(operB, &ccfg, &cmpB);
    mcpwm_new_comparator(operC, &ccfg, &cmpC);

    // GENERATORS
    mcpwm_generator_config_t gcfg = {};

    gcfg.gen_gpio_num = PHASE_A_PIN;
    mcpwm_new_generator(operA, &gcfg, &genA);

    gcfg.gen_gpio_num = PHASE_B_PIN;
    mcpwm_new_generator(operB, &gcfg, &genB);

    gcfg.gen_gpio_num = PHASE_C_PIN;
    mcpwm_new_generator(operC, &gcfg, &genC);

    // PWM Actions
    mcpwm_generator_set_action_on_timer_event(genA,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH));
    mcpwm_generator_set_action_on_compare_event(genA,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, cmpA, MCPWM_GEN_ACTION_LOW));

    mcpwm_generator_set_action_on_timer_event(genB,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH));
    mcpwm_generator_set_action_on_compare_event(genB,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, cmpB, MCPWM_GEN_ACTION_LOW));

    mcpwm_generator_set_action_on_timer_event(genC,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH));
    mcpwm_generator_set_action_on_compare_event(genC,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, cmpC, MCPWM_GEN_ACTION_LOW));

    mcpwm_timer_enable(timer);
    mcpwm_timer_start_stop(timer, MCPWM_TIMER_START_NO_STOP);

    // GPTIMER CONFIG
    gptimer_config_t gcfg_timer = {};
    gcfg_timer.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    gcfg_timer.direction = GPTIMER_COUNT_UP;
    gcfg_timer.resolution_hz = 1000000; // 1 MHz (1 µs ticks)

    gptimer_new_timer(&gcfg_timer, &gptimer);

    gptimer_event_callbacks_t cbs = {};
    cbs.on_alarm = onTimer;
    gptimer_register_event_callbacks(gptimer, &cbs, NULL);

    uint32_t alarm_count = 1000000UL / (SINE_FREQ * SINE_SAMPLES);

    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = alarm_count;
    alarm.reload_count = 0;
    alarm.flags.auto_reload_on_alarm = true;

    gptimer_set_alarm_action(gptimer, &alarm);
    gptimer_enable(gptimer);
    gptimer_start(gptimer);

    Serial.println("3-phase 400Hz SPWM running (GPTimer)");
}

void loop() {}