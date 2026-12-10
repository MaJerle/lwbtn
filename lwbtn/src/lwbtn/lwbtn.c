/**
 * \file            lwbtn.c
 * \brief           Lightweight button system
 */

/*
 * Copyright (c) 2026 Tilen MAJERLE
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Software,
 * and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE
 * AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 *
 * This file is part of LwBTN - Lightweight button manager.
 *
 * Author:          Tilen MAJERLE <tilen@majerle.eu>
 * Version:         v1.4.0
 */
#include <string.h>
#include "lwbtn/lwbtn.h"

#if LWBTN_CFG_GET_STATE_MODE > 2
#error "Invalid LWBTN_GET_STATE_MODE_CALLBACK configuration"
#endif

#define LWBTN_FLAG_MANUAL_STATE        ((uint16_t)0x0001) /*!< Manually set the state of the button */
#define LWBTN_FLAG_ONPRESS_SENT        ((uint16_t)0x0002) /*!< Flag indicates that on-press event has been sent */
#define LWBTN_FLAG_FIRST_INACTIVE_RCVD ((uint16_t)0x0004) /*!< First inactive received flag */
#define LWBTN_FLAG_IN_ONRELEASE        ((uint16_t)0x0008) /*!< Flag indicates on-release event is being sent */

/* Flags to clear on reset event */
#define LWBTN_FLAGS_CLEAR_ON_RESET                                                                                     \
    ((uint16_t)(LWBTN_FLAG_FIRST_INACTIVE_RCVD | LWBTN_FLAG_ONPRESS_SENT | LWBTN_FLAG_IN_ONRELEASE))

#if LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC
#define LWBTN_TIME_DEBOUNCE_PRESS_GET_MIN(btn) ((lwbtn_time_t)((btn)->time_debounce))
#else
#define LWBTN_TIME_DEBOUNCE_PRESS_GET_MIN(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_DEBOUNCE_PRESS)
#endif /* LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC */

#if LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC
#define LWBTN_TIME_DEBOUNCE_RELEASE_GET_MIN(btn) ((lwbtn_time_t)((btn)->time_debounce_release))
#else
#define LWBTN_TIME_DEBOUNCE_RELEASE_GET_MIN(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_DEBOUNCE_RELEASE)
#endif /* LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC */

#if LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC
#define LWBTN_TIME_CLICK_GET_PRESSED_MIN(btn) ((lwbtn_time_t)((btn)->time_click_pressed_min))
#else
#define LWBTN_TIME_CLICK_GET_PRESSED_MIN(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_CLICK_MIN)
#endif /* LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC */
#if LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC
#define LWBTN_TIME_CLICK_GET_PRESSED_MAX(btn) ((lwbtn_time_t)((btn)->time_click_pressed_max))
#else
#define LWBTN_TIME_CLICK_GET_PRESSED_MAX(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_CLICK_MAX)
#endif /* LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC */
#if LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC
#define LWBTN_TIME_CLICK_MAX_MULTI(btn) ((lwbtn_time_t)((btn)->time_click_multi_max))
#else
#define LWBTN_TIME_CLICK_MAX_MULTI(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_CLICK_MULTI_MAX)
#endif /* LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC */
#if LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC
#define LWBTN_TIME_KEEPALIVE_PERIOD(btn) ((lwbtn_time_t)((btn)->time_keepalive_period))
#else
#define LWBTN_TIME_KEEPALIVE_PERIOD(btn) ((lwbtn_time_t)LWBTN_CFG_TIME_KEEPALIVE_PERIOD)
#endif /* LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC */
#if LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC
#define LWBTN_CLICK_MAX_CONSECUTIVE(btn) ((btn)->max_consecutive)
#else
#define LWBTN_CLICK_MAX_CONSECUTIVE(btn) LWBTN_CFG_CLICK_MAX_CONSECUTIVE
#endif /* LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC */

/**
 * \brief           Get the current state of the button based on the configured mode
 *
 * \param           lwobj: LwBTN object instance
 * \param           btn: Button instance
 * \return          Current state of the button
 */
static inline uint8_t
prv_btn_get_state(lwbtn_t* lwobj, const lwbtn_btn_t* btn) {
#if LWBTN_CFG_GET_STATE_MODE == LWBTN_GET_STATE_MODE_CALLBACK
    /* Callback only */
    return lwobj->get_state_fn(lwobj, btn);
#elif LWBTN_CFG_GET_STATE_MODE == LWBTN_GET_STATE_MODE_MANUAL
    /* Manual only */
    return btn->curr_state;
#elif LWBTN_CFG_GET_STATE_MODE == LWBTN_GET_STATE_MODE_CALLBACK_OR_MANUAL
    /* Manual or callback */
    if (btn->flags & LWBTN_FLAG_MANUAL_STATE) {
        return btn->curr_state;
    }
    return lwobj->get_state_fn != NULL ? lwobj->get_state_fn(lwobj, btn) : 0;
#endif
}

/* Default button group instance */
static lwbtn_t lwbtn_default;
#define LWBTN_GET_LWOBJ(in_lwobj) ((in_lwobj) != NULL ? (in_lwobj) : (&lwbtn_default))

/**
 * \brief           Send event to the application and stop processing the button
 *                  if application called \ref lwbtn_reset for it from within the callback.
 *
 * Reset clears \ref LWBTN_FLAG_FIRST_INACTIVE_RCVD, which is always set at this point of processing.
 * Continuing would otherwise overwrite the freshly reset state (eg. set new click count),
 * resulting in events being sent after the reset.
 *
 * \note            Macro returns from the calling function. Use only within \ref prv_process_btn
 */
#define LWBTN_SEND_EVT(lwobj, btn, evt)                                                                                \
    do {                                                                                                               \
        (lwobj)->evt_fn((lwobj), (btn), (evt));                                                                        \
        if (!((btn)->flags & LWBTN_FLAG_FIRST_INACTIVE_RCVD)) {                                                        \
            return;                                                                                                    \
        }                                                                                                              \
    } while (0)

/**
 * \brief           Reset the active button states information
 *
 * \param           btn: Button object
 */
static void
prv_reset_btn(lwbtn_btn_t* btn) {
    btn->flags &= ~LWBTN_FLAGS_CLEAR_ON_RESET;
#if LWBTN_CFG_USE_CLICK
    btn->click.cnt = 0;
#endif /* LWBTN_CFG_USE_CLICK */
#if LWBTN_CFG_USE_KEEPALIVE
    btn->keepalive.cnt = 0;
#endif /* LWBTN_CFG_USE_KEEPALIVE */
}

/**
 * \brief           Process the button information and state
 *
 * \param[in]       lwobj: LwBTN instance. Set to `NULL` to use default one
 * \param[in]       btn: Button instance to process
 * \param[in]       mstime: Current milliseconds system time
 */
static void
prv_process_btn(lwbtn_t* lwobj, lwbtn_btn_t* btn, lwbtn_time_t mstime) {
    uint8_t new_state;

    /* Store process time first, to have it valid also within the event callbacks */
    btn->time_last_process = mstime;

    /* Get button state */
    new_state = prv_btn_get_state(lwobj, btn);

    /*
     * First state must be "inactive" before
     * any further button state is being processed.
     *
     * This is to prevent initial detected state on hardware errors,
     * or when button is kept pressed after the system/lib reset.
     *
     * When user uses manual state set (no callback system),
     * it is up to user to first call "set state" function and set state to inactive
     *
     * This features is also used for "button reset"
     */
    if (!(btn->flags & LWBTN_FLAG_FIRST_INACTIVE_RCVD)) {
        if (new_state) {
            return;
        }

        /* Reset all states, but keep the manual-state selection (if any) intact */
        btn->last_state = 0;
        btn->flags = (btn->flags & LWBTN_FLAG_MANUAL_STATE) | LWBTN_FLAG_FIRST_INACTIVE_RCVD;
#if LWBTN_CFG_USE_CLICK
        btn->click.cnt = 0; /* Never continue a click sequence from before the reset */
#endif                      /* LWBTN_CFG_USE_CLICK */
    }

    /* Button state has just changed */
    if (new_state != btn->last_state) {
        btn->time_state_change = mstime;
    }

#if !LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC && LWBTN_CFG_TIME_DEBOUNCE_PRESS > 0                                        \
    && !LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC && LWBTN_CFG_TIME_DEBOUNCE_RELEASE > 0
    /*
     * When the debounce (press or release) is in a static configuration, known at a compile time,
     * and the debounce time for both is enabled, we know that if the state has just changed,
     * then we will not process the on-press or on-release events.
     *
     * Because of that, we can keep the `else` in the building structure,
     * which will cause the system for an earlier return when the initial if statement fires (above)
     * that checks if the state has changed
     */
    else if (new_state) {
#else
    /*
     * When debounce is in dynamic mode (run-time configurable) or the static configuration
     * is configured as zero (no debouce), then:
     *
     * - Dynamic: We don't know what is the runtime user config, so it may be we will have no debounce
     * - Static: We know that user doesn't want debounce
     *
     * When there is a possibility for disabled debounce, we want to immediately
     * process the state change and not to wait next process function run.
     *
     * In this case, we cannot use `else if`. The blocks shall be processed independently
     */
    if (new_state) {
#endif

        /*
         * Handle debounce and send on-press event
         *
         * This is when we detect valid press
         */
        if (!(btn->flags & LWBTN_FLAG_ONPRESS_SENT)) {
            /*
             * Run if statement when:
             *
             * - Runtime mode is enabled -> user sets its own config for debounce
             * - Config debounce time for press is more than `0`
             */
#if LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC || LWBTN_CFG_TIME_DEBOUNCE_PRESS > 0
            if ((lwbtn_time_t)(mstime - btn->time_state_change) >= LWBTN_TIME_DEBOUNCE_PRESS_GET_MIN(btn))
#endif /* LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC || LWBTN_CFG_TIME_DEBOUNCE_PRESS> 0 */
            {
#if !LWBTN_CFG_CLICK_MAX_CONSECUTIVE_SEND_IMMEDIATELY
                /*
                 * Depending on the configuration,
                 * this part will send on-click event just before the next on-press release,
                 * if maximum number of consecutive clicks has been reached.
                 */
                if (btn->click.cnt > 0 && btn->click.cnt == LWBTN_CLICK_MAX_CONSECUTIVE(btn)) {
                    LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONCLICK);
                    btn->click.cnt = 0;
                }
#endif /* !LWBTN_CFG_CLICK_MAX_CONSECUTIVE_SEND_IMMEDIATELY */

                /*
                 * Start with new on-press.
                 *
                 * All press related states are set before the event is sent,
                 * so that they are valid within the on-press callback
                 */
                btn->flags |= LWBTN_FLAG_ONPRESS_SENT;
                btn->time_change = mstime; /* Button state has now changed */
#if LWBTN_CFG_USE_KEEPALIVE
                /* Set keep alive time */
                btn->keepalive.last_time = mstime;
                btn->keepalive.cnt = 0;
#endif /* LWBTN_CFG_USE_KEEPALIVE */
                LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONPRESS);
            }
#if LWBTN_CFG_USE_KEEPALIVE
        } else {
            /*
             * Handle keep alive, but only if on-press event has been sent
             * Keep alive is sent when valid press is being detected.
             *
             * Period is checked to be greater than 0 as part of the loop condition itself,
             * to prevent infinite loop situation when period is (dynamically, when enabled) set to 0
             *
             * If application calls \ref lwbtn_reset from within the keep-alive callback,
             * event sending macro stops the loop and no further events are sent.
             */
            while (LWBTN_TIME_KEEPALIVE_PERIOD(btn) > 0
                   && (lwbtn_time_t)(mstime - btn->keepalive.last_time) >= LWBTN_TIME_KEEPALIVE_PERIOD(btn)) {
                btn->keepalive.last_time += LWBTN_TIME_KEEPALIVE_PERIOD(btn);
                ++btn->keepalive.cnt;
                LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_KEEPALIVE);
            }
#endif /* LWBTN_CFG_USE_KEEPALIVE */
        }
    }

    /* Button is (still) released */
    else {
        /*
         * We only need to react if on-press event has even been started.
         *
         * Do nothing if that was not the case
         */
        if (btn->flags & LWBTN_FLAG_ONPRESS_SENT) {
            /*
             * Run if statement when:
             *
             * - Runtime mode is enabled -> user sets its own config for debounce
             * - Config debounce time for release is more than `0`
             */
#if LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC || LWBTN_CFG_TIME_DEBOUNCE_RELEASE > 0
            if ((lwbtn_time_t)(mstime - btn->time_state_change) >= LWBTN_TIME_DEBOUNCE_RELEASE_GET_MIN(btn))
#endif /* LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC || LWBTN_CFG_TIME_DEBOUNCE_RELEASE > 0 */
            {
                /*
                 * Handle on-release event.
                 *
                 * Button is not active anymore, but pressed time (and keep-alive counter)
                 * remain available within the on-release callback,
                 * so that application can check how long the button was pressed before release.
                 */
                btn->flags = (btn->flags & ~LWBTN_FLAG_ONPRESS_SENT) | LWBTN_FLAG_IN_ONRELEASE;
                LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONRELEASE);
                btn->flags &= ~LWBTN_FLAG_IN_ONRELEASE;
#if LWBTN_CFG_USE_KEEPALIVE
                /* Clear keep alive counter after release; still readable in on-release callback */
                btn->keepalive.cnt = 0;
#endif /* LWBTN_CFG_USE_KEEPALIVE */

#if LWBTN_CFG_USE_CLICK
                /* Check time validity for click event */
                if ((lwbtn_time_t)(mstime - btn->time_change) >= LWBTN_TIME_CLICK_GET_PRESSED_MIN(btn)
                    && (lwbtn_time_t)(mstime - btn->time_change) <= LWBTN_TIME_CLICK_GET_PRESSED_MAX(btn)) {

                    /*
                     * Increase consecutive clicks if max not reached yet
                     * and if time between two clicks is not long enough
                     *
                     * Otherwise we consider click as fresh one
                     */
                    if (btn->click.cnt > 0 && btn->click.cnt < LWBTN_CLICK_MAX_CONSECUTIVE(btn)
                        && (lwbtn_time_t)(mstime - btn->click.last_time) < LWBTN_TIME_CLICK_MAX_MULTI(btn)) {
                        ++btn->click.cnt;
                    } else {
                        /*
                         * Take care of any previous clicks if new one doesn't fit anymore in this context.
                         *
                         * This can only happen, if onpress started earlier than max consecutive time,
                         * while onrelease happened later than maximum consecutive time.
                         *
                         * In this case simply report previous state before setting new click.
                         */
                        if (btn->click.cnt > 0) {
                            LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONCLICK);
                        }
                        btn->click.cnt = 1;
                    }
                    btn->click.last_time = mstime;
                } else {
#if LWBTN_CFG_CLICK_CONSECUTIVE_KEEP_AFTER_SHORT_PRESS
                    /* If last press was too short, and previous sequence of clicks was positive, send event to user */
                    if (btn->click.cnt > 0
                        && (lwbtn_time_t)(mstime - btn->time_change) < LWBTN_TIME_CLICK_GET_PRESSED_MIN(btn)) {
                        LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONCLICK);
                    }
#endif /* LWBTN_CFG_CLICK_CONSECUTIVE_KEEP_AFTER_SHORT_PRESS */
                    /*
                     * There was an on-release event, but timing
                     * for click event detection is outside allowed window.
                     *
                     * Reset clicks counter -> not valid sequence for click event.
                     */
                    btn->click.cnt = 0;
                }

#if LWBTN_CFG_CLICK_MAX_CONSECUTIVE_SEND_IMMEDIATELY
                /*
                 * Depending on the configuration,
                 * this part will send on-click event immediately after release event,
                 * if maximum number of consecutive clicks has been reached.
                 */
                if (btn->click.cnt > 0 && btn->click.cnt == LWBTN_CLICK_MAX_CONSECUTIVE(btn)) {
                    LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONCLICK);
                    btn->click.cnt = 0;
                }
#endif /* LWBTN_CFG_CLICK_MAX_CONSECUTIVE_SEND_IMMEDIATELY */
#endif /* LWBTN_CFG_USE_CLICK */

                btn->time_change = mstime; /* Button state has now changed */
            }
#if LWBTN_CFG_USE_CLICK
        } else {
            /*
             * Based on the configuration, this part of the code
             * will send on-click event after certain timeout.
             *
             * This feature is useful if user prefers multi-click feature
             * that is reported only after last click event happened,
             * including number of clicks made by user
             */
            if (btn->click.cnt > 0) {
                if ((lwbtn_time_t)(mstime - btn->click.last_time) >= LWBTN_TIME_CLICK_MAX_MULTI(btn)) {
                    LWBTN_SEND_EVT(lwobj, btn, LWBTN_EVT_ONCLICK);
                    btn->click.cnt = 0;
                }
            }
#endif /* LWBTN_CFG_USE_CLICK */
        }
    }

    btn->last_state = new_state;
}

/**
 * \brief           Initialize button manager
 * \param[in]       lwobj: LwBTN instance. Set to `NULL` to use default one
 * \param[in]       btns: Array of buttons to process
 * \param[in]       btns_cnt: Number of buttons to process
 * \param[in]       get_state_fn: Pointer to function providing button state on demand.
 *                      May be set to `NULL` when \ref LWBTN_CFG_GET_STATE_MODE is set to manual.
 * \param[in]       evt_fn: Button event function callback
 * \note            Initialization clears and restores the LwBTN instance and button structures.
 *                  Set user arguments after calling this function.
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_init_ex(lwbtn_t* lwobj, lwbtn_btn_t* btns, uint16_t btns_cnt, lwbtn_get_state_fn get_state_fn,
              lwbtn_evt_fn evt_fn) {
    lwobj = LWBTN_GET_LWOBJ(lwobj);

    if (btns == NULL || btns_cnt == 0 || evt_fn == NULL
#if LWBTN_CFG_GET_STATE_MODE == LWBTN_GET_STATE_MODE_CALLBACK
        || get_state_fn == NULL /* Parameter is a must only in callback-only mode */
#endif                          /* LWBTN_CFG_GET_STATE_MODE == LWBTN_GET_STATE_MODE_CALLBACK */
    ) {
        return 0;
    }

    LWBTN_MEMSET(lwobj, 0x00, sizeof(*lwobj));
    LWBTN_MEMSET(btns, 0x00, sizeof(*btns) * btns_cnt);
    lwobj->btns = btns;
    lwobj->btns_cnt = btns_cnt;
    lwobj->evt_fn = evt_fn;
#if LWBTN_CFG_GET_STATE_MODE != LWBTN_GET_STATE_MODE_MANUAL
    lwobj->get_state_fn = get_state_fn;
#else
    (void)get_state_fn; /* May be unused */
#endif /* LWBTN_CFG_GET_STATE_MODE != LWBTN_GET_STATE_MODE_MANUAL */

    for (size_t idx = 0; idx < btns_cnt; ++idx) {
        lwbtn_btn_t* const btn = &btns[idx];

#if LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC
        btn->time_debounce = LWBTN_CFG_TIME_DEBOUNCE_PRESS;
#endif /* LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC */
#if LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC
        btn->time_debounce_release = LWBTN_CFG_TIME_DEBOUNCE_RELEASE;
#endif /* LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC */
#if LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC
        btn->time_keepalive_period = LWBTN_CFG_TIME_KEEPALIVE_PERIOD;
#endif /* LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC */

#if LWBTN_CFG_USE_CLICK || __DOXYGEN__
#if LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC
        btn->time_click_pressed_min = LWBTN_CFG_TIME_CLICK_MIN;
#endif /* LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC */
#if LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC
        btn->time_click_pressed_max = LWBTN_CFG_TIME_CLICK_MAX;
#endif /* LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC */
#if LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC
        btn->time_click_multi_max = LWBTN_CFG_TIME_CLICK_MULTI_MAX;
#endif /* LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC */
#if LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC
        btn->max_consecutive = LWBTN_CFG_CLICK_MAX_CONSECUTIVE;
#endif /* LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC */
#endif /* LWBTN_CFG_USE_CLICK || __DOXYGEN__ */
        prv_reset_btn(btn);
    }

    return 1;
}

/**
 * \brief           Button processing function, that reads the inputs and makes actions accordingly.
 *
 *                  It checks state of all the buttons, linked to the specific LwBTN instance (group).
 *
 * \param[in]       lwobj: LwBTN instance. Set to `NULL` to use default one
 * \param[in]       mstime: Current system time in milliseconds
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_process_ex(lwbtn_t* lwobj, lwbtn_time_t mstime) {
    lwobj = LWBTN_GET_LWOBJ(lwobj);

    /* Process all buttons */
    for (size_t index = 0; index < lwobj->btns_cnt; ++index) {
        prv_process_btn(lwobj, &lwobj->btns[index], mstime);
    }
    return 1;
}

/**
 * \brief           Process single button instance from the specific LwOBJ instance (group).
 *
 *                  This feature can be used if application wants to process the button events only
 *                  when interrupt hits (as a trigger). It gives user higher autonomy to decide which
 *                  and when it will call specific button processing.
 *
 * \param[in]       lwobj: LwBTN instance. Set to `NULL` to use default one
 * \param[in]       btn: Button object. Must not be set to `NULL`
 * \param[in]       mstime: Current system time in milliseconds
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_process_btn_ex(lwbtn_t* lwobj, lwbtn_btn_t* btn, lwbtn_time_t mstime) {
    if (btn != NULL) {
        prv_process_btn(LWBTN_GET_LWOBJ(lwobj), btn, mstime);
        return 1;
    }
    return 0;
}

#if LWBTN_CFG_GET_STATE_MODE != LWBTN_GET_STATE_MODE_CALLBACK || __DOXYGEN__

/**
 * \brief           Set button state to either "active" or "inactive".
 *
 * \note            Available only when \ref LWBTN_CFG_GET_STATE_MODE is NOT set to \ref LWBTN_GET_STATE_MODE_CALLBACK,
 *                  which implies that user can use callback or direct (dynamic configuration) state set
 *
 * \param[in]       btn: Button instance
 * \param[in]       state: New button state. `1` is for active (pressed), `0` is for inactive (released).
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_set_btn_state(lwbtn_btn_t* btn, uint8_t state) {
    btn->curr_state = state;
    btn->flags |= LWBTN_FLAG_MANUAL_STATE;
    return 1;
}

#endif /* LWBTN_CFG_GET_STATE_MODE != LWBTN_GET_STATE_MODE_CALLBACK || __DOXYGEN__ */

/**
 * \brief           Check if button is active.
 *
 *                  Active is considered when initial debounce period has been a pass.
 *                  This is the period between on-press and on-release events.
 *
 * \param[in]       btn: Button handle to check
 * \return          `1` if active, `0` otherwise
 */
uint8_t
lwbtn_is_btn_active(const lwbtn_btn_t* btn) {
    return btn != NULL && (btn->flags & LWBTN_FLAG_ONPRESS_SENT);
}

/**
 * \brief           Set the user argument for a button.
 *
 * \param[in]       btn: Button instance
 * \param[in]       arg: User-defined argument
 */
void
lwbtn_btn_set_arg(lwbtn_btn_t* btn, void* arg) {
    btn->arg = arg;
}

/**
 * \brief           Get the user argument for a button.
 *
 * \param[in]       btn: Button instance
 * \return          User-defined argument
 */
void*
lwbtn_btn_get_arg(const lwbtn_btn_t* btn) {
    return btn->arg;
}

/**
 * \brief           Check if button has been continuously pressed for at least `min_time` milliseconds.
 *
 *                  Pressed time is measured from the on-press event (after the press debounce)
 *                  until the last process call for this button.
 *                  Within the event callback, this is the time of the current process call.
 *
 * \note            Function returns `0` if button is not active (between on-press and on-release events),
 *                  except within the on-release event callback, where it returns pressed time state
 *                  just before the release (how long the button was pressed before it got released)
 *
 * \param[in]       btn: Button handle to check
 * \param[in]       min_time: Minimum pressed time in milliseconds (inclusive)
 * \return          `1` if button is active and pressed for at least `min_time` milliseconds, `0` otherwise
 * \sa              lwbtn_is_btn_pressed_between
 */
uint8_t
lwbtn_is_btn_pressed_at_least(const lwbtn_btn_t* btn, lwbtn_time_t min_time) {
    return lwbtn_is_btn_pressed_between(btn, min_time, (lwbtn_time_t)-1);
}

/**
 * \brief           Check if button has been continuously pressed for a time within the `[min_time, max_time]` range.
 *
 *                  Pressed time is measured from the on-press event (after the press debounce)
 *                  until the last process call for this button.
 *                  Within the event callback, this is the time of the current process call.
 *
 * \note            Function returns `0` if button is not active (between on-press and on-release events),
 *                  or if `min_time` is greater than `max_time`.
 *                  Within the on-release event callback, it checks how long the button was pressed before release
 *
 * \param[in]       btn: Button handle to check
 * \param[in]       min_time: Minimum pressed time in milliseconds (inclusive)
 * \param[in]       max_time: Maximum pressed time in milliseconds (inclusive)
 * \return          `1` if button is active and pressed time is `>= min_time` and `<= max_time`, `0` otherwise
 * \sa              lwbtn_is_btn_pressed_at_least
 */
uint8_t
lwbtn_is_btn_pressed_between(const lwbtn_btn_t* btn, lwbtn_time_t min_time, lwbtn_time_t max_time) {
    if (btn != NULL && (btn->flags & (LWBTN_FLAG_ONPRESS_SENT | LWBTN_FLAG_IN_ONRELEASE))) {
        lwbtn_time_t pressed_time = (lwbtn_time_t)(btn->time_last_process - btn->time_change);
        return pressed_time >= min_time && pressed_time <= max_time;
    }
    return 0;
}

/**
 * \brief           Reset button or buttons state to default
 *
 *                  When reset is called, and if button is pressed (active),
 *                  no further events will be called up until we receive
 *                  the new valid press action.
 *
 *                  A typical use case would be when application needs to react
 *                  on a long press (several keep alive events).
 *
 *                  Consider the use case where user runs the GUI and long press changes the screen.
 *                  The new screen has its own button handling method, which performs some other action (eg. "go home"
 *                  action).
 *
 *                  Calling the reset function will prevent new screen to continue receiving the events
 *                  and forces the user to release the button and press it again.
 *
 * \note            If button is reset during active time, there will be no further events
 *                  for this button sent to the application, up until a new valid on-press is detected.
 *                  It is safe to call this function from within the event callback (eg. keep-alive event).
 *
 * Reset scope depends on the parameters:
 *
 *  - `btn` is non-NULL: only that button is reset, regardless of the `lwobj` value
 *  - `btn` is `NULL`, `lwobj` is non-NULL: all buttons of the `lwobj` instance are reset
 *  - `btn` is `NULL`, `lwobj` is `NULL`: all buttons of the default instance are reset
 *
 * \param[in]       lwobj: LwBTN instance whose buttons to reset. Set to `NULL` to use default one.
 *                      Ignored when `btn` is non-NULL
 * \param[in]       btn: Button object to reset. Set to `NULL` to reset all buttons of the `lwobj` instance
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_reset(lwbtn_t* lwobj, lwbtn_btn_t* btn) {
    if (btn != NULL) {
        prv_reset_btn(btn);
    } else {
        lwobj = LWBTN_GET_LWOBJ(lwobj);
        for (size_t idx = 0; idx < lwobj->btns_cnt; ++idx) {
            prv_reset_btn(&lwobj->btns[idx]);
        }
    }
    return 1;
}

/* Debounce configuration functions */

/**
 * \brief           Get debounce time for on-press detection, for specific button.
 *                  This is the time in milliseconds to wait for a stable state after the button is pressed,
 *                  before the on-press event is sent to the application.
 * \param[in]       btn: Button instance to get debounce press time for
 * \return          Debounce press time in `ms`
 */
lwbtn_time_t
lwbtn_debounce_get_press_time(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_DEBOUNCE_PRESS_GET_MIN(btn);
}

#if LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set debounce time for on-press detection, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC feature is enabled
 *
 * \param[in]       btn: Button instance to set debounce press time for
 * \param[in]       time: New debounce press time in `ms`
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_debounce_set_press_time(lwbtn_btn_t* btn, lwbtn_time_t time) {
    btn->time_debounce = time;
    return 1;
}

#endif /* LWBTN_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get debounce time for on-release detection, for specific button.
 *                  This is the time in milliseconds to wait for a stable state after the button is released,
 *                  before the on-release event is sent to the application.
 * \param[in]       btn: Button instance to get debounce release time for
 * \return          Debounce release time in `ms`
 */
lwbtn_time_t
lwbtn_debounce_get_release_time(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_DEBOUNCE_RELEASE_GET_MIN(btn);
}

#if LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set debounce time for on-release detection, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC feature is enabled
 *
 * \param[in]       btn: Button instance to set debounce release time for
 * \param[in]       time: New debounce release time in `ms`
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_debounce_set_release_time(lwbtn_btn_t* btn, lwbtn_time_t time) {
    btn->time_debounce_release = time;
    return 1;
}

#endif /* LWBTN_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC || __DOXYGEN__ */

#if LWBTN_CFG_USE_CLICK || __DOXYGEN__

/**
 * \brief           Get minimum pressed time for valid click event, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK feature is enabled
 *
 * \param[in]       btn: Button instance to get minimum click time for
 * \return          Minimum click time in `ms`
 */
lwbtn_time_t
lwbtn_click_get_time_min(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_CLICK_GET_PRESSED_MIN(btn);
}

#if LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set minimum pressed time for valid click event, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK and
 *                  \ref LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC are both enabled
 *
 * \param[in]       btn: Button instance to set minimum click time for
 * \param[in]       time: New minimum click time in `ms`
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_click_set_time_min(lwbtn_btn_t* btn, lwbtn_time_t time) {
    btn->time_click_pressed_min = time;
    return 1;
}

#endif /* LWBTN_CFG_TIME_CLICK_MIN_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get maximum pressed time for valid click event, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK feature is enabled
 *
 * \param[in]       btn: Button instance to get maximum click time for
 * \return          Maximum click time in `ms`
 */
lwbtn_time_t
lwbtn_click_get_time_max(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_CLICK_GET_PRESSED_MAX(btn);
}

#if LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set maximum pressed time for valid click event, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK and
 *                  \ref LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC are both enabled
 *
 * \param[in]       btn: Button instance to set maximum click time for
 * \param[in]       time: New maximum click time in `ms`
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_click_set_time_max(lwbtn_btn_t* btn, lwbtn_time_t time) {
    btn->time_click_pressed_max = time;
    return 1;
}

#endif /* LWBTN_CFG_TIME_CLICK_MAX_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get maximum time between `2` clicks to be considered consecutive, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK feature is enabled
 *
 * \param[in]       btn: Button instance to get maximum multi-click time for
 * \return          Maximum multi-click time in `ms`
 */
lwbtn_time_t
lwbtn_click_get_time_multi_max(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_CLICK_MAX_MULTI(btn);
}

#if LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set maximum time between `2` clicks to be considered consecutive, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK and
 *                  \ref LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC are both enabled
 *
 * \param[in]       btn: Button instance to set maximum multi-click time for
 * \param[in]       time: New maximum multi-click time in `ms`
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_click_set_time_multi_max(lwbtn_btn_t* btn, lwbtn_time_t time) {
    btn->time_click_multi_max = time;
    return 1;
}

#endif /* LWBTN_CFG_TIME_CLICK_MULTI_MAX_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get max number of consecutive clicks, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK feature is enabled
 *
 * \param[in]       btn: Button instance to get max number of consecutive clicks for
 * \return          Max number of consecutive clicks
 */
uint8_t
lwbtn_click_get_max_consecutive(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_CLICK_MAX_CONSECUTIVE(btn);
}

#if LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set max number of consecutive clicks, for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK and
 *                  \ref LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC are both enabled
 *
 * \param[in]       btn: Button instance to set max number of consecutive clicks for
 * \param[in]       max: New max number of consecutive clicks
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_click_set_max_consecutive(lwbtn_btn_t* btn, uint8_t max) {
    btn->max_consecutive = max;
    return 1;
}

#endif /* LWBTN_CFG_CLICK_MAX_CONSECUTIVE_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get number of consecutive click events on a button since the last events.
 *
 *                  This function is useful in the application callback event function.
 *
 * \note            Available only when \ref LWBTN_CFG_USE_CLICK feature is enabled
 *
 * \param[in]       btn: Button instance to get number of clicks
 * \return          Number of consecutive clicks on a button
 */
uint8_t
lwbtn_click_get_count(const lwbtn_btn_t* btn) {
    return btn->click.cnt;
}

#endif /* LWBTN_CFG_USE_CLICK || __DOXYGEN__ */

#if LWBTN_CFG_USE_KEEPALIVE || __DOXYGEN__

/* Keep alive configuration functions */

/**
 * \brief           Get keep alive period for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_KEEPALIVE feature is enabled
 *
 * \param[in]       btn: Button instance to get keep alive period for
 * \return          Keep alive period in `ms`
 */
lwbtn_time_t
lwbtn_keepalive_get_period(const lwbtn_btn_t* btn) {
    (void)btn; /* May be unused */
    return LWBTN_TIME_KEEPALIVE_PERIOD(btn);
}

#if LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC || __DOXYGEN__

/**
 * \brief           Set keep alive period for specific button
 *
 * \note            Available only when \ref LWBTN_CFG_USE_KEEPALIVE and
 *                  \ref LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC are both enabled
 *
 * \param[in]       btn: Button instance to set keep alive period for
 * \param[in]       period: New keep alive period in `ms`.
 *                      Set to `0` to disable the keep alive for specific button
 * \return          `1` on success, `0` otherwise
 */
uint8_t
lwbtn_keepalive_set_period(lwbtn_btn_t* btn, lwbtn_time_t period) {
    btn->time_keepalive_period = period;
    return 1;
}

#endif /* LWBTN_CFG_TIME_KEEPALIVE_PERIOD_DYNAMIC || __DOXYGEN__ */

/**
 * \brief           Get actual number of keep alive counts since the last on-press event.
 *                  It is set to `0` if btn isn't pressed.
 *
 *                  This function is useful in the application callback event function.
 *
 * \note            Available only when \ref LWBTN_CFG_USE_KEEPALIVE feature is enabled
 *
 * \param[in]       btn: Button instance to get keep alive count for
 * \return          Number of keep alive events since on-press event
 * \sa              lwbtn_keepalive_get_count_for_time
 */
uint16_t
lwbtn_keepalive_get_count(const lwbtn_btn_t* btn) {
    return btn->keepalive.cnt;
}

#endif /* LWBTN_CFG_USE_KEEPALIVE || __DOXYGEN__ */
