#include "u_globals.glsl"
#include "u_grass.glsl"

layout(location = 0) in vec3 aPosition;
layout(location = 2) in vec2 aUV1;

out vec4 fragPos;
out vec4 fragPosWorld;
out vec3 fragNormalWorld;
out vec2 fragUV1;
flat out int fragInstanceID;

void main() {
    vec3 clusterToCamera = uGrassClusters[gl_InstanceID].positionVariant.xyz - uCameraPosition.xyz;
    float A = asin(smoothstep(0.5 * uGrassRadius, uGrassRadius, length(clusterToCamera)));
    mat4 pitch = mat4(
        1.0, 0.0, 0.0, 0.0,
        0.0, cos(A), sin(A), 0.0,
        0.0, -sin(A), cos(A), 0.0,
        0.0, 0.0, 0.0, 1.0);

    mat4 M = pitch * uView;
    vec3 right = vec3(M[0][0], M[1][0], M[2][0]);
    vec3 up = vec3(M[0][1], M[1][1], M[2][1]);

    fragPos = vec4(aPosition, 1.0);
    fragPosWorld = vec4(uGrassClusters[gl_InstanceID].positionVariant.xyz +
                            right * aPosition.x * uGrassQuadSize.x +
                            up * aPosition.y * uGrassQuadSize.y,
                        1.0);

    if (uWorldAmbientColor.w == 2.0) {
        vec2 base = uGrassClusters[gl_InstanceID].positionVariant.xy;
        float seed = fract(sin(dot(base,vec2(12.37,7.53)))*1763.5);
        float clump = sin(dot(base, vec2(.52,.38)));
        float size = (.96 + .42*seed + .18*clump) * (1.-smoothstep(.65*uGrassRadius,uGrassRadius,length(clusterToCamera)));
        float t = uWaterTime * .09817477; // continuous at 64s wrap
        float sway = sin(dot(base,vec2(.75,.31))-t*23.)*.058 +
                     sin(dot(base,vec2(1.7,-.8))-t*43.+seed)*.023;
        fragPosWorld.xyz += (size-1.) * (right*aPosition.x*uGrassQuadSize.x +
                                          up*aPosition.y*uGrassQuadSize.y);
        fragPosWorld.xy += vec2(1.,.36)*sway*size*aPosition.y*aPosition.y;
    }
    gl_Position = uProjection * uView * fragPosWorld;

    fragNormalWorld = cross(right, up);
    fragUV1 = aUV1;
    fragInstanceID = gl_InstanceID;
}
