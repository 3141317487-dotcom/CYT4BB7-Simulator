#include "pvc.h"
#include <math.h>
#include <string.h>

static float limit(float x,float low,float high) {
    return x<low?low:(x>high?high:x);
}

void pvc_reset(PvcState *s) {
    memset(s,0,sizeof *s);
    s->aim=s->near_aim=-1;
}

// Camera right is positive. Servo left is positive, as in the CYT4BB7 project.
static float pursuit(const PvcState *s,int i,const PvcConfig *cfg,float cx,float cy) {
    float x=(s->path[i][0]-cx)/cfg->pixels_per_m;
    float y=(cy-s->path[i][1])/cfg->pixels_per_m+cfg->wheelbase_m;
    return -atan2f(2*cfg->wheelbase_m*x,x*x+y*y)*57.2957795f/cfg->servo_to_wheel;
}

int pvc_step(PvcState *s,const PvcConfig *cfg,const unsigned char image[][PVC_W],
             const float map_x[][PVC_W],const float map_y[][PVC_W]) {
    const int origin_y=(int)(PVC_H*.78f);
    const float cx=map_x[origin_y][PVC_W/2], cy=map_y[origin_y][PVC_W/2];
    float previous=PVC_W/2;
    float near_cost=1e6f, far_cost=1e6f;
    s->left_n=s->right_n=s->path_n=0;
    s->aim=s->near_aim=-1;
    s->pure_deg=0;

    // Follow one contiguous bright strip from near to far. Reject clipped
    // borders, zebra fragments and wide mouths rather than inventing edges.
    for (int v=origin_y;v>=0;--v) {
        float best=1e6f;
        int left=-1, right=-1;
        for (int u=0;u<PVC_W;) {
            if (image[v][u]<PVC_THRESHOLD) { ++u; continue; }
            int a=u;
            while (u<PVC_W && image[v][u]>=PVC_THRESHOLD) ++u;
            int b=u-1;
            if (a==0 || b==PVC_W-1) continue;
            float dx=map_x[v][b]-map_x[v][a], dy=map_y[v][b]-map_y[v][a];
            float width=hypotf(dx,dy)/cfg->pixels_per_m;
            float offset=fabsf(.5f*(a+b)-previous);
            if (width<.55f*cfg->road_width_m || width>1.75f*cfg->road_width_m ||
                offset> PVC_W*.20f || offset>=best) continue;
            left=a; right=b;
            best=offset;
        }
        if (left<0) continue;
        previous=.5f*(left+right);
        int i=s->path_n;
        float x=.5f*(map_x[v][left]+map_x[v][right]);
        float y=.5f*(map_y[v][left]+map_y[v][right]);
        float forward=(cy-y)/cfg->pixels_per_m+cfg->wheelbase_m;
        if (forward>1.4f) break;
        if (!isfinite(x) || !isfinite(y) || forward<.05f) continue;
        s->left[i][0]=left; s->left[i][1]=v;
        s->right[i][0]=right; s->right[i][1]=v;
        s->left_n=s->right_n=++s->path_n;
        s->path[i][0]=x; s->path[i][1]=y;
        if (forward<.31f) continue;
        float cost=fabsf(forward-cfg->preview_m);
        if (cost<far_cost) { far_cost=cost; s->aim=i; }
        cost=fabsf(forward-cfg->near_m);
        if (cost<near_cost) { near_cost=cost; s->near_aim=i; }
    }

    if (s->aim<0 || s->path_n<4 || far_cost>.35f) {
        s->aim=s->near_aim=-1;
        if (++s->missing*cfg->dt>.08f) {
            float step=55.f*cfg->dt;
            s->command_deg+=limit(-s->command_deg,-step,step);
        }
        return 0;
    }

    // Use the same pure-pursuit geometry, but measure preview from the rear
    // axle. A second, closer point reduces corner cutting on bend transitions.
    float far=pursuit(s,s->aim,cfg,cx,cy);
    float near=pursuit(s,s->near_aim,cfg,cx,cy);
    s->pure_deg=.75f*far+.25f*near;
    float target=limit(s->pure_deg,-14.5f,14.5f);
    float step=115.f*cfg->dt;
    s->command_deg+=limit(target-s->command_deg,-step,step);
    s->missing=0;
    return 1;
}
