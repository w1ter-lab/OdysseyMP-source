// Blend waves at different scales and directions in world space so the pattern
// stays continuous across room meshes with different UV scales.
vec2 waterWave(vec2 position, vec2 direction, float frequency, float cycles, float steepness) {
    // Integer cycles over the scene clock's 64-second period avoid a seam.
    float phase = frequency * dot(position, direction) + cycles * (6.28318530718 / 64.0) * uWaterTime;
    float detail = 1.0 - smoothstep(0.5, 2.0, fwidth(phase));
    return direction * (steepness * detail * cos(phase));
}

vec2 waterSlope(vec2 position) {
    return waterWave(position, vec2(0.8, 0.6), 2.8, -17.0, 0.090)
         + waterWave(position, vec2(-0.6, 0.8), 5.3, -26.0, 0.058)
         + waterWave(position, vec2(0.28, -0.96), 10.1, -39.0, 0.036);
}

vec3 waterNormal(vec3 baseNormal, vec3 surfaceNormal, vec2 slope) {
    vec3 gradient = vec3(slope, 0.0);
    vec3 tangentGradient = gradient - surfaceNormal * dot(gradient, surfaceNormal);
    return normalize(baseNormal - tangentGradient);
}

float waterReflectionScale(vec3 normal, vec3 viewDir) {
    float grazing = 1.0 - clamp(dot(normal, viewDir), 0.0, 1.0);
    return 0.65 + 0.9 * pow(grazing, 5.0);
}
