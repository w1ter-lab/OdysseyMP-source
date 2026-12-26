#include "u_screeneffect.glsl"

uniform sampler2D sMainTex;

noperspective in vec2 fragUV1;

out vec4 fragColor;

void main() {
    vec4 center = texture(sMainTex, fragUV1);
    vec3 n = textureOffset(sMainTex, fragUV1, ivec2(0, 1)).rgb;
    vec3 s = textureOffset(sMainTex, fragUV1, ivec2(0, -1)).rgb;
    vec3 w = textureOffset(sMainTex, fragUV1, ivec2(-1, 0)).rgb;
    vec3 e = textureOffset(sMainTex, fragUV1, ivec2(1, 0)).rgb;

    // Avoid reintroducing hard outlines after AA. Reduce gain across
    // silhouettes and never create a new local minimum or maximum.
    vec3 lo = min(center.rgb, min(min(n, s), min(w, e)));
    vec3 hi = max(center.rgb, max(max(n, s), max(w, e)));
    vec3 span = hi - lo;
    float contrast = max(span.r, max(span.g, span.b));
    float gain = min(uSharpenAmount, 1.0) * mix(1.0, 0.12, smoothstep(0.06, 0.35, contrast));
    vec3 detail = center.rgb - 0.25 * (n + s + w + e);
    fragColor = vec4(clamp(center.rgb + gain * detail, lo, hi), center.a);
}
