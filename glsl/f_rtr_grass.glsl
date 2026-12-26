#include "u_globals.glsl"
#include "u_grass.glsl"
#include "u_locals.glsl"

#include "i_forcesight.glsl"
#include "i_hash.glsl"
#include "i_hashedalpha.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sLightmap;

in vec4 fragPos;
in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in vec2 fragUV1;
flat in int fragInstanceID;

layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragHilights;

vec3 telosLight(vec3 light, vec3 w) {
    if (uWorldAmbientColor.w == 2.0) {
        float sun = smoothstep(-.8,1.2,sin(dot(w.xy,vec2(.15,.093))) +
                    .55*sin(dot(w.xy,vec2(-.26,.19))));
        vec3 fill=vec3(.118,.147,.152);
        return light*mix(vec3(1.08,1.15,1.1),vec3(1.36,1.31,1.12),sun)+fill;
    }
    if (uWorldAmbientColor.w == 3.0)
        return light*vec3(.83,.924,1.02)+vec3(.034,.045,.072);
    return light;
}
void main() {
    vec2 uv = vec2(0.5) * fragUV1;
    uv.y += 0.5 * (int(uGrassClusters[fragInstanceID].positionVariant[3]) / 2);
    uv.x += 0.5 * (int(uGrassClusters[fragInstanceID].positionVariant[3]) % 2);

    vec4 mainTexSample = texture(sMainTex, uv);
    if (uWorldAmbientColor.w == 2.0) {
        float v = .66+.45*fragUV1.y;
        mainTexSample.rgb *= v * vec3(1.04,1.10,.88);
    }
    hashedAlphaTest(mainTexSample.a, fragPos.xyz);

    vec3 color = mainTexSample.rgb;
    if (isFeatureEnabled(FEATURE_LIGHTMAP)) {
        vec4 lightmapSample = texture(sLightmap, uGrassClusters[fragInstanceID].lightmapUV);
        color *= telosLight(lightmapSample.rgb,fragPosWorld.xyz);
    }
    if (uForceSight.x > 0.5) {
        color = forceSightGrey(color);
    }
    fragColor = vec4(color, 1.0);
    fragHilights = vec4(0.0);
}
