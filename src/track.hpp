#pragma once
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

constexpr double pi = 3.141592653589793;
constexpr double rad = pi / 180;
struct V {
    double x = 0, y = 0;
    V operator+(V v) const { return {x + v.x, y + v.y}; }
    V operator-(V v) const { return {x - v.x, y - v.y}; }
    V operator*(double k) const { return {x*k, y*k}; }
    double dot(V v) const { return x*v.x + y*v.y; }
    double len() const { return std::hypot(x,y); }
    V right() const { return {-y,x}; }
};
inline V direction(double a) { return {std::cos(a), std::sin(a)}; }
inline double wrap(double a) { return std::remainder(a, 2*pi); }
struct Pose {
    V p;
    double a = 0; // screen coordinates, positive clockwise
    V forward() const { return direction(a); }
    Pose travel(double distance, double curvature = 0) const;
};
struct Segment { Pose start; double s, length, curvature; };
struct Marker { Pose pose; double s; };
struct Ring { Marker tangent; double radius; int side; }; // -1 left, +1 right

struct Track {
    static constexpr int ppm = 200;
    static constexpr int ground = 42, white = 237, black = 14;
    std::string name;
    double width = .45, w = 7, h = 5, length = 0;
    std::vector<Segment> road;
    std::vector<Marker> crossings, stripes;
    std::vector<Ring> rings;
    int nx = 0, ny = 0;
    std::vector<unsigned char> texture;

    explicit Track(const std::filesystem::path &file);
    Pose at(double s) const;
    double nearest(V p) const;
    Pose closestPose(V p) const;
    unsigned char gray(double x, double y) const {
        if (!(x >= 0 && x < w && y >= 0 && y < h)) return ground;
        return texture[int(y*ppm)*nx + int(x*ppm)];
    }
private:
    void paint();
};
