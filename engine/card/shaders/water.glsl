// Water. Four things come from it to the eye: the sky that it mirrors, the sun that glitters on its waves, its own colour, and what lies
// in it, the darker the longer the way through the water. Needs `frame`, sky.glsl, clouds.glsl and shadow.glsl.
layout(set = 2, binding = 3) uniform sampler2D mirrored_clouds;  // the cloud map, smaller, and in ever smaller sizes
layout(set = 2, binding = 4) uniform sampler2D wave_map;         // slopes, see view/water.hpp
layout(set = 2, binding = 5) uniform sampler2D beds;             // the depth of what lies behind the water, as in world.vert; 0 for nothing

const int kMostWaters = 8, kWaveSizes = 3;
struct Water {
    vec4 colour;             // what deep water sends back; w: by how much a metre of it weakens light (its logarithm)
    vec4 rough;              // x: the usual slope of its waves
    vec4 waves[kWaveSizes];  // xy: the direction of the square's first edge, zw: where the eye lies in the square
};
layout(set = 3, binding = 2) uniform Waters {
    Water waters[kMostWaters];
    vec4 more;  // x: so many metres away far land begins, whose water has no bed. y: 0 if there are no beds at all
};

const float kStraight = 0.02;                                   // of light that falls straight on water, so much is thrown back
const vec3 kWaveEdges = vec3(64.0, 16.0, 8.0), kShares = vec3(0.70, 0.60, 0.39);  // the squares of the shares add up to 1
const float kSteepInMap = 0.22;

// How much of the light a smooth surface throws back (Fresnel's law in Schlick's short form). `straight`: the cosine of the angle.
float thrown_back(float straight) { return kStraight + (1.0 - kStraight) * pow(1.0 - straight, 5.0); }

// The same for all waves within a pixel together, whose slopes spread by `spread`. Rough water never becomes a full mirror, since at a flat
// angle one sees mostly the sides of the waves that are turned to the eye. From Bruneton, Neyret, Holzschuch: Real-time Realistic
// Ocean Lighting (2010), formula 16.
float thrown_back(float straight, float spread) {
    return kStraight + (1.0 - kStraight) * pow(1.0 - straight, 5.0 * exp(-2.69 * spread)) / (1.0 + 22.7 * pow(spread, 1.5));
}

// The slope towards east and south in xy, and in z how much the slopes within this pixel spread round it (the mean of their squares).
vec3 waves_at(Water water, vec2 from_eye) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < kWaveSizes; ++i) {
        const vec4 square = water.waves[i];
        const vec2 first = square.xy, second = vec2(-square.y, square.x);
        const vec3 found = texture(wave_map, vec2(dot(from_eye, first), dot(from_eye, second)) / kWaveEdges[i] + square.zw).xyz;
        sum += vec3((first * found.x + second * found.y) * kShares[i], max(found.z - dot(found.xy, found.xy), 0.0) * kShares[i] * kShares[i]);
    }
    const float scale = water.rough.x / kSteepInMap;
    return sum * vec3(scale, scale, scale * scale);
}

// How bright the waves within a pixel shine with the sun, for a sun that shines 1 on white paper turned to it. Each wave is a small mirror;
// those that lie just between eye and sun show it. How many do is a bell curve round the pixel's own slope (Beckmann's
// distribution), and Kelemen's short form of the rest counts those that others hide.
float glitter(vec3 normal, vec3 to_eye, float spread) {
    const vec3 to_sun = frame.to_sun.xyz, between = normalize(to_eye + to_sun);
    const float up = dot(between, normal), sun = dot(normal, to_sun), turned = dot(between, to_sun);
    if (up <= 0.0 || sun <= 0.0) {
        return 0.0;
    }
    // The sun is a disc and not a point. In a perfect mirror it is as large as in the sky, where sky.frag draws it.
    const float wide = spread + 0.0078 * 0.0078 / 4.0, square = up * up;
    const float many = exp((square - 1.0) / (square * wide)) / (3.14159 * wide * square * square);
    // Paper sends the sun's light into all directions, so for the same light in one of them pi stands before it.
    return 3.14159 * sun * many * thrown_back(turned) / (4.0 * turned * turned);
}

// rgb: the light that comes from the water itself. a: how much of what lies behind it is hidden.
vec4 water_at(Water water, vec3 from_eye, vec3 outward) {
    const float far = length(from_eye);
    const vec3 to_eye = -from_eye / far;
    // Waves are for level water. Falling water is white and rough, which it cannot be yet.
    const vec3 wave = outward.y > 0.5 ? waves_at(water, from_eye.xz) : vec3(0.0, 0.0, water.rough.x * water.rough.x);
    const vec3 normal = normalize(outward - vec3(wave.x, 0.0, wave.y));
    // Where a wave turns its back to the eye, another one before it is seen instead.
    const float straight = max(dot(normal, to_eye), 0.02), spread = sqrt(wave.z);
    const float mirrors = thrown_back(straight, spread);

    vec3 bounced = reflect(-to_eye, normal);
    bounced = normalize(vec3(bounced.x, abs(bounced.y), bounced.z));  // what bounces downwards meets another wave, and then goes up
    // A slope turns the mirrored look by twice its angle. The map's width is 180 degrees.
    const float blur = log2(1.0 + 2.0 * spread / 3.14159 * float(textureSize(mirrored_clouds, 0).x));
    vec4 found = mirrored_in_picture(from_eye, outward, bounced, 2.0 * spread);
    found = shared_by_four(vec4(found.rgb * found.a, found.a), spread);
    const vec3 sky = behind_clouds(mirrored_clouds, sky_towards(bounced), bounced, blur) * (1.0 - found.a) + found.rgb;

    const float sun = dot(outward, frame.to_sun.xyz) > 0.0 ? sun_arrives(from_eye, outward, outward, false) : 0.0;
    const vec3 glint = sun > 0.0 ? frame.sun_light.rgb * (sun * glitter(normal, to_eye, wave.z)) : vec3(0.0);
    // What goes in, is turned round in the water, and comes out again. In a shadow only the sky's light goes in.
    const float goes_in = max(dot(outward, frame.to_sun.xyz), 0.0);
    const vec3 light = frame.sun_light.rgb * (sun * goes_in * (1.0 - thrown_back(goes_in))) + frame.sky_light[2].rgb * 0.93;  // 7 % of a whole sky

    // Behind the water: the way of the look through it, and the way that the light took down there.
    const float behind = texelFetch(beds, ivec2(gl_FragCoord.xy), 0).r;
    float passes = 0.0;
    if (behind > 0.0 && more.y > 0.0) {
        const float ahead = dot(from_eye, frame.forward.xyz);
        // At an edge the picture of the beds may show what stands before the water. Then the way is long, and nothing shimmers there.
        const float way = abs(frame.forward.w / (behind * ahead) - 1.0) * far;
        passes = exp(-water.colour.w * way * (1.0 + abs(to_eye.y))) * (1.0 - smoothstep(0.6 * more.x, more.x, far));
    }
    const float hidden = 1.0 - passes * (1.0 - mirrors);
    const vec3 seen = water.colour.rgb * light * ((1.0 - passes) * (1.0 - mirrors)) + sky * mirrors + glint;
    const float air = exp(-far / frame.to_sun.w);  // as in hazy(), but only for the part that is water
    return vec4(mix(sky_towards(-to_eye) * hidden, seen, air), hidden);
}
