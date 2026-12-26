#include "u_locals.glsl"

uniform sampler2D sMainTex;

noperspective in vec2 fragUV1;

out vec4 fragColor;

// Separable Catmull-Rom with the two positive lobes combined in hardware.
// Clamp against the central footprint to avoid halos on stars and subtitles.
vec3 upscaleMovie(vec2 uv, vec2 size) {
    vec2 p = uv * size - 0.5;
    vec2 f = fract(p);
    vec2 origin = floor(p) + 0.5;
    vec2 a = -0.5 * f * (1.0 - f) * (1.0 - f);
    vec2 c = -0.5 * f * f * (1.0 - f);
    vec2 b = 1.0 - a - c;
    vec2 t = (f * (0.5 + f * (2.0 - 1.5 * f))) / b;
    vec2 lo = (origin - 1.0) / size;
    vec2 mid = (origin + t) / size;
    vec2 hi = (origin + 2.0) / size;
    vec3 col =
        a.y * (a.x * textureLod(sMainTex, lo, 0.0).rgb +
               b.x * textureLod(sMainTex, vec2(mid.x, lo.y), 0.0).rgb +
               c.x * textureLod(sMainTex, vec2(hi.x, lo.y), 0.0).rgb) +
        b.y * (a.x * textureLod(sMainTex, vec2(lo.x, mid.y), 0.0).rgb +
               b.x * textureLod(sMainTex, mid, 0.0).rgb +
               c.x * textureLod(sMainTex, vec2(hi.x, mid.y), 0.0).rgb) +
        c.y * (a.x * textureLod(sMainTex, vec2(lo.x, hi.y), 0.0).rgb +
               b.x * textureLod(sMainTex, vec2(mid.x, hi.y), 0.0).rgb +
               c.x * textureLod(sMainTex, hi, 0.0).rgb);
    vec3 p00 = textureLod(sMainTex, origin / size, 0.0).rgb;
    vec3 p10 = textureLod(sMainTex, (origin + vec2(1,0)) / size, 0.0).rgb;
    vec3 p01 = textureLod(sMainTex, (origin + vec2(0,1)) / size, 0.0).rgb;
    vec3 p11 = textureLod(sMainTex, (origin + 1.0) / size, 0.0).rgb;
    // A small bounded detail lift for compressed footage. Never extrapolate
    // beyond the nearest four source colours, even on hard cuts to black.
    vec3 detail = col - 0.25 * (p00 + p10 + p01 + p11);
    col += clamp(0.30 * detail, vec3(-0.025), vec3(0.025));
    return clamp(col, min(min(p00,p10),min(p01,p11)), max(max(p00,p10),max(p01,p11)));
}

void main() {
    vec2 uv = vec2(uUV * vec3(fragUV1, 1.0));
    vec4 mainTexSample = texture(sMainTex, uv);
    if (isFeatureEnabled(FEATURE_TEXTURECLARITY)) {
        mainTexSample.rgb = upscaleMovie(uv, vec2(textureSize(sMainTex, 0)));
    }
    fragColor = vec4(uColor.rgb * mainTexSample.rgb, uColor.a * mainTexSample.a);
}
