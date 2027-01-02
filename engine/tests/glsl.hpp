// As much of GLSL as C++ needs to read one of the card's files that only reckons: so a test without a graphics card can hold it against what stands in
// C++ for the same sums. It is included inside of a namespace, after <cmath>.
struct vec3 {
    float x = 0, y = 0, z = 0;
    vec3() = default;
    explicit vec3(double all) : vec3(all, all, all) {}
    vec3(double x_, double y_, double z_) : x(static_cast<float>(x_)), y(static_cast<float>(y_)), z(static_cast<float>(z_)) {}
    friend vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend vec3 operator*(vec3 a, vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
    friend vec3 operator*(vec3 a, double by) { return a * vec3(by); }
};
inline double min(double a, double b) { return a < b ? a : b; }
inline double max(double a, double b) { return a > b ? a : b; }
inline double clamp(double v, double low, double high) { return min(max(v, low), high); }
inline vec3 clamp(vec3 v, double low, double high) { return {clamp(v.x, low, high), clamp(v.y, low, high), clamp(v.z, low, high)}; }
inline double dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double sqrt(double v) { return std::sqrt(v); }
inline double exp(double v) { return std::exp(v); }
inline double sin(double v) { return std::sin(v); }
inline double abs(double v) { return std::abs(v); }
inline vec3 pow(vec3 v, vec3 by) { return {std::pow(v.x, by.x), std::pow(v.y, by.y), std::pow(v.z, by.z)}; }
