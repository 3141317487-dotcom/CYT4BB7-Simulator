#pragma once

// Standalone C99 follower. No board headers, dynamic allocations or map route.
#ifdef __cplusplus
extern "C" {
#endif

enum { PVC_W=188, PVC_H=120, PVC_THRESHOLD=140 };
typedef struct {
    float wheelbase_m, road_width_m, pixels_per_m, servo_to_wheel;
    float preview_m, near_m, dt;
} PvcConfig;

typedef struct {
    int left[PVC_H][2], right[PVC_H][2];    // raw pixels, (column, row)
    int left_n, right_n;
    float path[PVC_H][2];                    // coordinates in the calibrated plane
    int path_n, aim, near_aim;
    float pure_deg, command_deg;
    int missing;
} PvcState;

void pvc_reset(PvcState *s);
int pvc_step(PvcState *s, const PvcConfig *cfg,
             const unsigned char image[][PVC_W],
             const float map_x[][PVC_W], const float map_y[][PVC_W]);

#ifdef __cplusplus
}
#endif
