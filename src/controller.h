#pragma once
#include "board_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { T_KP, T_KI, T_KD, T_FILTER, T_LIMIT, T_IMAX,
       T_ROW, T_RING_ROW, T_OFFSET, T_WINDOW, T_CLIP, T_AIM, T_CROSS, T_COUNT };
typedef struct { float v[T_COUNT]; } Tuning;
typedef struct { float p, i, d; } Terms;
Tuning controller_defaults(void);
void controller_configure(Tuning tuning);

typedef struct { int seed, window, subtract; } Thresholds;
typedef unsigned char BinaryImage[MT9V03X_H][MT9V03X_W];
typedef struct {
    int index; // Equal-distance sample index, -1 if absent
    float x, y; // Calibrated plane, not raw pixels
} Corner;
enum { JUNCTION_NONE, JUNCTION_BEGIN, JUNCTION_IN };
typedef struct {
    int state;
    Corner near_left, near_right, far_left, far_right;
    int far_left_n, far_right_n;
    float aim_m;
    int ring_phase, ring_right, scan_row;
} Junction;

// All views point into the live firmware buffers until the next frame.
typedef struct {
    const int (*left)[2], (*right)[2];
    const float (*path)[2];
    int left_n, right_n, left_samples, right_samples, path_n;
    int valid, aim, use_right, pwm;
    float servo, pure, kp, kd;
    int starts; // Calls into the left (bit 0) and right (bit 1) tracers, or -1.
    Thresholds thresholds;
    Junction junction;
    const int (*far_left)[2], (*far_right)[2];
    Terms terms;
} Telemetry;

typedef float Plane[MT9V03X_H][MT9V03X_W];
extern unsigned char mt9v03x_image[MT9V03X_H][MT9V03X_W];
extern const Plane mapx, mapy;
extern Plane camera_x, camera_y;

void controller_reset(void);
Telemetry controller_run(void);
void controller_rewind_frame(void);
#if WITH_PROJECT
int preview_threshold(int x, int y, Thresholds thresholds);
void preview_adaptive(BinaryImage output, Thresholds thresholds);
#endif

#ifdef __cplusplus
}
#endif
