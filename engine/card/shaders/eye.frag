#version 450
// One single pixel: what the exposure is multiplied by, see view/eye.hpp. It never leaves the card, so nobody waits for it.
layout(set = 2, binding = 0) uniform sampler2D small;   // the picture's light, 1/32 as wide
layout(set = 2, binding = 1) uniform sampler2D before;  // what this gave last time
layout(std140, set = 3, binding = 0) uniform Eye { float exposure, usual, follows, narrowest, widest, opens, closes, first; };  // opens, closes: the share of the way done in this picture

layout(location = 0) in vec2 at;
layout(location = 0) out float eye;

void main() {
    const ivec2 size = textureSize(small, 0), looks = (size + 1) / 2;  // each look between four of its pixels
    float sum = 0.0;
    for (int y = 0; y < looks.y; ++y) {
        for (int x = 0; x < looks.x; ++x) {
            const vec3 light = textureLod(small, (vec2(x, y) * 2.0 + 1.0) / vec2(size), 0.0).rgb;
            sum += log2(clamp(dot(light, vec3(0.2126, 0.7152, 0.0722)) * exposure, 1e-5, 1e5));
        }
    }
    const float middle = exp2(sum / float(looks.x * looks.y));
    const float wanted = clamp(pow(usual / middle, follows), narrowest, widest);
    const float now = texelFetch(before, ivec2(0), 0).r;
    const float way = log2(wanted) - log2(now);
    // As good as there, for nobody sees 0.07 %: then it keeps still, or the last digits of these sums would make single pixels tremble for ever.
    eye = first > 0.0 ? wanted : abs(way) < 1e-3 ? now : now * exp2(way * (way > 0.0 ? opens : closes));
    if (!(eye >= narrowest && eye <= widest)) {  // nor would a number that is none ever go away again
        eye = clamp(wanted, narrowest, widest);
    }
}
