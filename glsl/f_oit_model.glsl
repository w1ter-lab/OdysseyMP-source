#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_forcesight.glsl"
#include "i_luma.glsl"
#include "i_math.glsl"
#include "i_lighting.glsl"
#include "i_normalmap.glsl"
#include "i_oit.glsl"
#include "i_water.glsl"

#include "i_envmap.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sLightmap;
uniform sampler2D sEnvMap;
uniform sampler2D sNormalMap;
uniform sampler2DArray sBumpMapArray;
uniform samplerCube sEnvMapCube;

in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in vec2 fragUV1;
in vec2 fragUV2;
in vec3 fragObjectAmbient;
in vec3 fragObjectDiffuse;
in mat3 fragTBN;

layout(location = 0) out vec4 fragColor1;
layout(location = 1) out vec4 fragColor2;

vec3 getNormal(vec2 uv) {
    if (isFeatureEnabled(FEATURE_NORMALMAP)) {
        return normalFromNormalMap(sNormalMap, uv, fragTBN);
    } else if (isFeatureEnabled(FEATURE_BUMPMAP)) {
        return normalFromBumpMap(sBumpMapArray, uv, fragTBN);
    } else {
        return normalize(fragNormalWorld);
    }
}

// A programmed body overlay (design note v14_programmed_effects): the
// texture on the mesh UVs, unlit, a flipbook frame when it is an array,
// added to what is behind it when additive (as "Lighten" particles are not:
// it is a layer, weighted by its brightness), else alpha blended.
void shellMain(vec2 uv) {
    vec4 texel = uSurfaceParams.z > 0.5
                     ? texture(sBumpMapArray, vec3(uv, float(uBumpMapFrame)))
                     : texture(sMainTex, uv);
    vec3 color = texel.rgb * uColor.rgb;
    float alpha;
    if (uSurfaceParams.w > 0.5) {
        color *= texel.a * uColor.a;
        alpha = clamp(rgbToLuma(color), 0.0, 1.0);
        if (alpha < 0.002) {
            discard;
        }
        color /= alpha;
    } else {
        alpha = texel.a * uColor.a;
        if (alpha < 0.002) {
            discard;
        }
    }
    float w = OIT_weight(gl_FragCoord.z, alpha);
    fragColor1 = vec4(color * w, alpha);
    fragColor2 = vec4(w, 0.0, 0.0, 0.0);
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
    if (isFeatureEnabled(FEATURE_SHELL)) {
        shellMain(uv);
        return;
    }

    bool highWater = isFeatureEnabled(FEATURE_WATERQUALITY);
    vec2 ripple = vec2(0.0);
    if (highWater) {
        ripple = waterSlope(fragPosWorld.xy);
        uv += 0.025 * ripple;
    }
    vec4 mainTexSample = texture(sMainTex, uv);
    mainTexSample = fbMonitor(sMainTex, uv, mainTexSample);
    vec3 diffuseColor = mainTexSample.rgb;
    float diffuseAlpha = mainTexSample.a;
    if (isFeatureEnabled(FEATURE_SABER) && uParticleParams.z > 0.5) {
        // Lightsaber glow: the bright middle of the blade texture goes
        // towards white (the core); the edges keep the blade colour (the halo).
        float core = smoothstep(0.45, 0.9, rgbToLuma(diffuseColor));
        diffuseColor = mix(diffuseColor, vec3(1.0), 0.55 * core);
    }

    vec3 normal = getNormal(uv);
    if (highWater) {
        normal = waterNormal(normal, normalize(fragNormalWorld), ripple);
    }

    float objectAlpha = uColor.a;
    if (!isFeatureEnabled(FEATURE_ENVMAP)) {
        objectAlpha *= diffuseAlpha;
    }
    if (objectAlpha == 0.0) {
        discard;
    }

    vec3 ambient = vec3(0.0);
    vec3 diffuse = uSelfIllumColor.rgb;
    if (isFeatureEnabled(FEATURE_LIGHTMAP)) {
        vec4 lightmapSample = texture(sLightmap, fragUV2);
        diffuse += lightmapSample.rgb;
        if (isFeatureEnabled(FEATURE_WATER)) {
            diffuse = mix(vec3(1.0), diffuse, 0.2);
        }
    } else if (!isFeatureEnabled(FEATURE_STATIC) && !isFeatureEnabled(FEATURE_OBJECTLIGHTS)) {
        ambient += uAmbientColor.rgb * uWorldAmbientColor.rgb;
    }
    if (isFeatureEnabled(FEATURE_OBJECTLIGHTS)) {
        // Lit per vertex in v_model (fixed-function look).
        ambient += fragObjectAmbient;
        diffuse += fragObjectDiffuse;
    }
    for (int i = 0; i < uNumLights; ++i) {
        if (isFeatureEnabled(FEATURE_OBJECTLIGHTS)) {
            break;
        }
        if (isFeatureEnabled(FEATURE_STATIC) && uLights[i].dynamicType != LIGHT_DYNAMIC_TYPE_ALL) {
            continue;
        }
        vec3 lightPos = uLights[i].position.xyz - fragPosWorld.xyz;
        float lightDist = length(lightPos);
        if (lightDist > uLights[i].radius) { // reach ends at the radius (was compared with radius squared)
            continue;
        }
        vec3 lightDir = lightPos / max(1e-4, lightDist);
        float diff = max(0.0, dot(normal, lightDir));
        float attenuation = lightAttenuationQuadratic(uLights[i], lightDist);
        vec3 lightColor = uLights[i].color.rgb;
        if (uLights[i].ambientOnly) {
            ambient += uLights[i].multiplier * attenuation * uAmbientColor.rgb * lightColor;
        } else {
            diffuse += uLights[i].multiplier * diff * attenuation * uDiffuseColor.rgb * lightColor;
        }
    }
    vec3 lighting = min(vec3(1.0), ambient + max(vec3(0.0), diffuse));

    vec3 objectColor = lighting * uColor.rgb * diffuseColor;
    if (uForceSight.x > 0.5 && isFeatureEnabled(FEATURE_FORCEGLOW)) {
        // Force Sight glow (upstream #356), added over the scene: its own
        // colour weighted by the texture's coverage.
        objectAlpha = diffuseAlpha * FORCE_SIGHT_GLOW_ALPHA;
        if (objectAlpha == 0.0) {
            discard;
        }
        objectColor = forceSightGlow(diffuseColor, uForceSightColor) / objectAlpha;
        float glowWeight = OIT_weight(gl_FragCoord.z, objectAlpha);
        fragColor1 = vec4(objectColor * glowWeight, objectAlpha);
        fragColor2 = vec4(glowWeight, 0.0, 0.0, 0.0);
        return;
    }
    if (uForceSight.x > 0.5) {
        objectColor = forceSightGrey(objectColor);
        objectAlpha *= uForceSightColor.a;
    } else {
        if (isFeatureEnabled(FEATURE_ENVMAP)) {
            vec3 I = normalize(fragPosWorld.xyz - uCameraPosition.xyz);
            vec3 R = reflect(I, normal);
            vec4 envmapSample = sampleEnvMap(sEnvMap, sEnvMapCube, R);
            float envScale = highWater ? waterReflectionScale(normal, -I) : 1.0;
            objectColor += envmapSample.rgb * (1.0 - diffuseAlpha) * envScale;
        }
        if (isFeatureEnabled(FEATURE_WATER)) {
            objectColor *= uWaterAlpha;
        }
    }

    if (isFeatureEnabled(FEATURE_PREMULALPHA)) {
        // Convert the lit SRC_ALPHA contribution, not unlit texture RGB.
        // Zero-light additive surfaces must contribute neither color nor opacity.
        objectColor *= objectAlpha;
        objectAlpha = clamp(rgbToLuma(objectColor), 0.0, 1.0);
        if (objectAlpha == 0.0) {
            discard;
        }
        objectColor /= objectAlpha;
    }

    float w = OIT_weight(gl_FragCoord.z, objectAlpha);
    fragColor1 = vec4(objectColor * w, objectAlpha);
    fragColor2 = vec4(w, 0.0, 0.0, 0.0);
}
