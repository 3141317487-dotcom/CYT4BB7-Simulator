#include "controller.h"
#include <stdlib.h>
unsigned char mt9v03x_image[MT9V03X_H][MT9V03X_W];
Plane camera_x, camera_y;

#if WITH_PROJECT
#include "zf_common_headfile.h"
#include "camera_param.h"
#include "imgproc.h"
#include "smotor.h"

uint8 mt9v03x_finish_flag;
static Tuning pc;
static int pwm, observed_aim, observed_starts;
static float observed_pure;
static Thresholds observed_thresholds;

void pwm_init(int pin, int freq, int duty) {
    (void)pin;
    (void)freq;
    pwm = duty;
}

void pwm_set_duty(int pin, int duty) {
    (void)pin;
    pwm = duty;
}

// Only this translation unit selects the camera tables. The original arrays
// from camera_param.c remain available to the simulator under their own names.
#define mapx camera_x
#define mapy camera_y
#include "firmware_cross.inc"
// Observe entry into each tracer, even if it returns zero points. The original
// seed search, thresholds, arguments and tracer bodies are left untouched.
#define findline_lefthand_adaptive(...) (observed_starts |= 1, findline_lefthand_adaptive(__VA_ARGS__))
#define findline_righthand_adaptive(...) (observed_starts |= 2, findline_righthand_adaptive(__VA_ARGS__))
#include "firmware_frame.inc"
#undef findline_lefthand_adaptive
#undef findline_righthand_adaptive
#undef mapx
#undef mapy

// The current firmware carries these quantities between images. Re-evaluating
// a paused image must not apply a second PD update or change the retained PWM.
static struct {
    pid_param_t pid;
    enum track_type_e side;
    float angle;
    int pwm;
    cross_state_t cross;
    int missing;
#ifdef CIRCLE_H
    circle_state_t ring;
#endif
} before;

void controller_rewind_frame(void) {
    servo_pid = before.pid;
    track_type = before.side;
    angle = before.angle;
    pwm = before.pwm;
    cross_type = before.cross;
    not_have_line = before.missing;
#ifdef CIRCLE_H
    circle = before.ring;
#endif
}

static int saved;
static pid_param_t initial_pid;
static enum track_type_e initial_side;

Tuning controller_defaults(void) {
    if (!saved) {
        initial_pid = servo_pid;
        initial_side = track_type;
        saved = 1;
    }
#if PC_SWEEP
    return (Tuning){0};
#else
    return (Tuning){{initial_pid.kp, initial_pid.ki, initial_pid.kd, initial_pid.low_pass,
                     PC_LIMIT, initial_pid.i_max, PC_BEGIN_Y, PC_RING_ROW, PC_OFFSET,
                     PC_BLOCK_SIZE, PC_CLIP_VALUE, PC_AIM, PC_CROSS}};
#endif
}

void controller_configure(Tuning tuning) {
    (void)controller_defaults();
    pc = tuning;
    servo_pid = initial_pid;
#if !PC_SWEEP
    servo_pid.kp = pc.v[T_KP];
    servo_pid.ki = pc.v[T_KI];
    servo_pid.kd = pc.v[T_KD];
    servo_pid.low_pass = pc.v[T_FILTER];
    servo_pid.i_max = pc.v[T_IMAX];
#endif
    track_type = initial_side;
    cross_type = CROSS_NONE;
    not_have_line = 0;
#ifdef CIRCLE_H
    circle = (circle_state_t){0};
#endif
    track_valid = 0;
    angle = 0;
    rptsn_num = 0;
    smotor_init();
}

void controller_reset(void) { controller_configure(controller_defaults()); }

static Corner corner_at(const float points[][2], int count, int id) {
    if (id < 0 || id >= count || id >= MT9V03X_H) return (Corner){-1, 0, 0};
    return (Corner){id, points[id][0], points[id][1]};
}

Telemetry controller_run(void) {
    before.pid = servo_pid;
    before.side = track_type;
    before.angle = angle;
    before.pwm = pwm;
    before.cross = cross_type;
    before.missing = not_have_line;
#ifdef CIRCLE_H
    before.ring = circle;
#endif
    mt9v03x_finish_flag = 1;
    observed_starts = 0;
    observed_aim = -1;
    observed_pure = 0;
    firmware_frame();
    const int inside = cross_type == CROSS_IN;
    const int active = cross_type != CROSS_NONE;
    Junction junction = {
        inside ? JUNCTION_IN : cross_type == CROSS_BEGIN ? JUNCTION_BEGIN : JUNCTION_NONE,
        corner_at(rpts0s, rpts0a_num, Lpt0_rpts0s_id),
        corner_at(rpts1s, rpts1a_num, Lpt1_rpts1s_id),
        corner_at(far_rpts0s, far_rpts0s_num, active ? far_Lpt0_rpts0s_id : -1),
        corner_at(far_rpts1s, far_rpts1s_num, active ? far_Lpt1_rpts1s_id : -1),
        active ? far_ipts0_num : 0, active ? far_ipts1_num : 0, aim_distance,
#ifdef CIRCLE_H
        circle.phase, circle.inner == TRACK_RIGHT, begin_y
#else
        0, 0, 0
#endif
    };
    return (Telemetry){
        ipts0, ipts1, rptsn,
        ipts0_num, ipts1_num, rpts0s_num, rpts1s_num, track_valid ? rptsn_num : 0,
        track_valid, observed_aim, track_type == TRACK_RIGHT, pwm,
        angle, observed_pure, servo_pid.kp, servo_pid.kd, observed_starts, observed_thresholds,
        junction, far_ipts0, far_ipts1,
        {servo_pid.kp * servo_pid.out_p, servo_pid.ki * servo_pid.out_i, servo_pid.kd * servo_pid.out_d}
    };
}
#else
Tuning controller_defaults(void) { return (Tuning){0}; }
void controller_configure(Tuning tuning) { (void)tuning; abort(); }
// Standalone tests must not silently fall back to any firmware implementation.
void controller_reset(void) { abort(); }
void controller_rewind_frame(void) { abort(); }
Telemetry controller_run(void) { abort(); }
#endif

