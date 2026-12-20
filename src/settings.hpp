#pragma once

// Simulation-only assumptions. Distances are in metres, angles in degrees.
// The physical car and the camera have not been measured yet.
namespace cfg {
constexpr double wheelbase = .20;
constexpr double trackWidth = .16;
constexpr double tyreRadius = .031;    // illustrative wheel for the 3D model
constexpr double speed = 1.0;           // initial rear axle speed (m/s)
constexpr double servoLag = .050;       // actuator time constant (s)
constexpr double steeringSign = -1;     // firmware +angle steers left
constexpr double steeringRatio = 2.4;   // wheel degrees per command degree
#ifdef PC_PIXELS_PER_METER
constexpr double mapScale = PC_PIXELS_PER_METER;
#else
constexpr double mapScale = 102;        // standalone calibration pixels / metre
#endif
constexpr double nominalRoadWidth = .45;
constexpr double farPreview = .60;      // from rear axle
constexpr double nearPreview = .43;

// Effective pinhole intrinsics for the resized 188 x 120 sensor image.
// Height in metres, fx/fy in pixels, pitch positive down. Estimated, not measured.
struct Lens { double height, fx, fy, pitchDeg; };
constexpr Lens raisedLens{.37, 91, 65, 30};
// Fixed mount relative to the rear axle. The central ray at row 93 meets
// the ground at the front axle. A change of intrinsics must not move the mount.
constexpr double cameraForward = -.04104765848202003;
// Legacy calibration is kept only for offline regression runs.
constexpr Lens legacyLens{.30, 110, 110, 33};
constexpr double cameraRight = 0;
constexpr double legacyForward = -.055;
constexpr double cameraYawDeg = 0;
constexpr double lostSeconds = .50;     // pause for inspection after this interval
}
