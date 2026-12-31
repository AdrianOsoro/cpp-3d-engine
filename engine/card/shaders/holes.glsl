// Holes that a picture cuts into a surface: hair, leaves, a fence. Where its fourth number is below `cut`, there is nothing.
// Smaller pictures have thin hairs mixed with the nothing beside them. So the farther away, the more counts as there, or hair would grow thin and vanish.
float how_there(sampler2DArray picture, vec3 at, float cut) {
    const float level = max(textureQueryLod(picture, at.xy).x, 0.0);
    return texture(picture, at).a * (1.0 + 0.25 * level) - cut;
}
