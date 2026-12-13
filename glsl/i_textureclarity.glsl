// Lift local colour contrast while the level-zero texture is magnified.
// The usual mip/anisotropic filtering takes over once the footprint grows.
vec4 sampleWorldColour(sampler2D source, vec2 uv) {
    vec4 colour = texture(source, uv);
    if (!isFeatureEnabled(FEATURE_TEXTURECLARITY)) {
        return colour;
    }

    vec2 dimensions = vec2(textureSize(source, 0));
    vec2 texelUv = uv * dimensions;
    vec2 dx = dFdx(texelUv);
    vec2 dy = dFdy(texelUv);
    float footprint = max(length(dx), length(dy));
    float weight = 1.0 - smoothstep(0.65, 1.15, footprint);
    if (weight <= 0.0) {
        return colour;
    }

    vec2 texel = 1.0 / dimensions;
    vec2 x = vec2(texel.x, 0.0);
    vec2 y = vec2(0.0, texel.y);
    vec3 neighbours = 0.25 * (
        textureLod(source, uv - x, 0.0).rgb + textureLod(source, uv + x, 0.0).rgb +
        textureLod(source, uv - y, 0.0).rgb + textureLod(source, uv + y, 0.0).rgb);
    vec3 detail = clamp(colour.rgb - neighbours, vec3(-0.075), vec3(0.075));
    colour.rgb = clamp(colour.rgb + (0.72 * weight) * detail, 0.0, 1.0);
    return colour;
}
