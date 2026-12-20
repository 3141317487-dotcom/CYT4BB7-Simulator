// This host translation unit replaces a separate compilation of imgproc.c.
// The unmodified file still defines the tracers and calc_local_threshold.
#include "controller.h"
#include "imgproc.c"

int preview_threshold(int x, int y, Thresholds t) {
    // The tracer tests forward/diagonal neighbours at its current centre.
    // For the full-frame diagnostic, evaluate each pixel at its own centre,
    // clamping only the window centre where the kernel would leave the image.
    int half = t.window / 2;
    int cx = func_limit_ab(x, half, MT9V03X_W - 1 - half);
    int cy = func_limit_ab(y, half, MT9V03X_H - 1 - half);
    return calc_local_threshold(cx, cy, t.window, t.subtract);
}

void preview_adaptive(BinaryImage output, Thresholds t) {
    for (int y = 0; y < MT9V03X_H; ++y) {
        for (int x = 0; x < MT9V03X_W; ++x) {
            int threshold = preview_threshold(x, y, t);
            output[y][x] = mt9v03x_image[y][x] < threshold ? 0 : 255;
        }
    }
}
