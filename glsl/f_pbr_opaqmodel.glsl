#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_gbuf.glsl"
#include "i_hash.glsl"
#include "i_hashedalpha.glsl"
#include "i_math.glsl"
#include "i_normalmap.glsl"
#include "i_textureclarity.glsl"
#include "i_water.glsl"

#include "i_envmap.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sLightmap;
uniform sampler2D sEnvMap;
uniform sampler2D sNormalMap;
uniform sampler2DArray sBumpMapArray;
uniform samplerCube sEnvMapCube;

in vec4 fragPos;
in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in vec2 fragUV1;
in vec2 fragUV2;
in mat3 fragTBN;

layout(location = 0) out vec4 fragDiffuseColor;
layout(location = 1) out vec4 fragEyeNormal;
layout(location = 2) out vec4 fragLightmapColor;
layout(location = 3) out vec4 fragSelfIllumColor;

vec3 getNormal(vec2 uv) {
    if (isFeatureEnabled(FEATURE_NORMALMAP)) {
        vec3 mapped = normalFromNormalMap(sNormalMap, uv, fragTBN);
        if (isFeatureEnabled(FEATURE_SURFACEDETAIL)) {
            // Surface detail (Tier 4): a generated map, at its strength.
            return normalize(mix(normalize(fragNormalWorld), mapped, uSurfaceParams.x));
        }
        return mapped;
    } else if (isFeatureEnabled(FEATURE_BUMPMAP)) {
        return normalFromBumpMap(sBumpMapArray, uv, fragTBN);
    } else {
        return normalize(fragNormalWorld);
    }
}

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
// Peragus 2K medical displays. Only opt in assets with the exact RGB signature.
// Keep the original frame and scales, and replace the central plot only.
vec4 fbMonitor(sampler2D source, vec2 uv, vec4 original) {
    if (any(notEqual(textureSize(source,0),ivec2(2048)))) return original;
    if (any(notEqual(ivec3(round(texelFetch(source,ivec2(0,0),0).rgb*255.0)),ivec3(5,28,15)))) return original;
    if (any(notEqual(ivec3(round(texelFetch(source,ivec2(1,0),0).rgb*255.0)),ivec3(7,11,29)))) return original;
    ivec3 code=ivec3(round(texelFetch(source,ivec2(2,0),0).rgb*255.0));
    if(code.g!=9 || code.b!=18 || code.r<4 || code.r>6) return original;
    vec2 p=fract(uv)*2.0-1.0;
    if(abs(p.x)>.69 || abs(p.y)>.73) return original;
    float t=uWaterTime/64.0; // Scene clock wraps every 64 seconds. Whole cycles only.
    vec3 ink=code.r==4 ? vec3(.27,1.,.70) : code.r==6 ? vec3(1.,.61,.14) : vec3(.22,.82,1.);
    vec3 col=vec3(.014,.064,.145)+vec3(.012,.065,.11)*(1.-min(length(p),1.));
    vec2 grid=abs(fract(p*7.+.5)-.5);
    col+=.13*ink*(1.-smoothstep(.012,.056,min(grid.x,grid.y)));
    float dist, tail;
    if(code.r==5){
        float r=length(p);
        float a=atan(p.y,p.x)/6.2831853;
        tail=fract(t*32.-a);
        dist=min(abs(r-.56),min(abs(r-.34),abs(r-.13)));
        if(r<.56) col+=ink*(.55*exp(-tail*10.)+.65*exp(-tail*95.));
        if(r<.56 && min(abs(p.x),abs(p.y))<.009)col+=ink*.28;
    }else{
        float speed=code.r==4?76.:88.;
        float wave=(p.x+.69)*1.24+t*speed+float(code.r)*.31;
        float z=fract(wave+.5)-.5;
        float pulse=.084*exp(-510.*(z+.21)*(z+.21))
                   -.14*exp(-1450.*(z+.046)*(z+.046))
                   +.53*exp(-1230.*z*z)
                   -.24*exp(-880.*(z-.057)*(z-.057))
                   +.15*exp(-170.*(z-.25)*(z-.25));
        float delta=abs(p.y-pulse);
        // Keep fast slopes visible even at normal playing distance.
        float slope=abs(-.168*510.*(z+.21)*exp(-510.*(z+.21)*(z+.21))
                    +.28*1450.*(z+.046)*exp(-1450.*(z+.046)*(z+.046))
                    -1.06*1230.*z*exp(-1230.*z*z)
                    +.48*880.*(z-.057)*exp(-880.*(z-.057)*(z-.057))
                    -.30*170.*(z-.25)*exp(-170.*(z-.25)*(z-.25)));
        dist=delta*inversesqrt(1.+min(55.,slope*slope));
    }
    col+=ink*(.65*(1.-smoothstep(.009,.037,dist))+.29*exp(-dist*16.));
    return vec4(min(col*.78,vec3(1.)),original.a);
}

void main() {
    vec2 uv = vec2(uUV * vec3(fragUV1, 1.0));
    bool highWater = isFeatureEnabled(FEATURE_WATERQUALITY);
    vec2 ripple = vec2(0.0);
    if (highWater) {
        ripple = waterSlope(fragPosWorld.xy);
        uv += 0.025 * ripple;
    }
    vec3 normal = getNormal(uv);
    if (highWater) {
        normal = waterNormal(normal, normalize(fragNormalWorld), ripple);
    }
    vec4 mainTexSample = sampleWorldColour(sMainTex, uv);
    mainTexSample = fbMonitor(sMainTex, uv, mainTexSample);

    if (!isFeatureEnabled(FEATURE_ENVMAP)) {
        if (isFeatureEnabled(FEATURE_HASHEDALPHATEST)) {
            hashedAlphaTest(mainTexSample.a, fragPos.xyz);
        } else if (mainTexSample.a == 0.0) {
            discard;
        }
    }

    vec4 diffuseColor = mainTexSample;
    if (isFeatureEnabled(FEATURE_WATER)) {
        diffuseColor *= uWaterAlpha;
    }
    float features = packGeometryFeatures(isFeatureEnabled(FEATURE_ENVMAPCUBE),
                                          isFeatureEnabled(FEATURE_SHADOWS),
                                          isFeatureEnabled(FEATURE_FOG));

    vec3 eyeNormal = transpose(mat3(uViewInv)) * normal;
    eyeNormal = 0.5 * eyeNormal + 0.5;

    fragDiffuseColor = diffuseColor;
    fragLightmapColor = isFeatureEnabled(FEATURE_LIGHTMAP)
                            ? vec4(telosLight(texture(sLightmap, fragUV2).rgb,fragPosWorld.xyz), features)
                            : vec4(vec3(1.0), features);
    fragSelfIllumColor = vec4(uSelfIllumColor.rgb, uEnvMapDerivedLayer / 255.0);
    fragEyeNormal = vec4(eyeNormal, 0.0);
}
