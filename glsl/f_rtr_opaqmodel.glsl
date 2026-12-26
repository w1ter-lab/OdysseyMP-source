#include "u_globals.glsl"
#include "u_locals.glsl"

#include "i_fog.glsl"
#include "i_forcesight.glsl"
#include "i_hash.glsl"
#include "i_lighting.glsl"
#include "i_math.glsl"

#include "i_envmap.glsl"
#include "i_hashedalpha.glsl"
#include "i_normalmap.glsl"
#include "i_textureclarity.glsl"
#include "i_shadowmap.glsl"
#include "i_water.glsl"

uniform sampler2D sMainTex;
uniform sampler2D sNormalMap;
uniform sampler2D sMaterialMap;
uniform sampler2D sLightmap;
uniform sampler2D sEnvMap;
uniform sampler2DArray sBumpMapArray;
uniform sampler2DArray sShadowMap;
uniform samplerCube sEnvMapCube;
uniform samplerCube sShadowMapCube;

in vec4 fragPosWorld;
in vec3 fragNormalWorld;
in mat3 fragTBN;
in vec2 fragUV1;
in vec2 fragUV2;
in vec3 fragObjectAmbient;
in vec3 fragObjectDiffuse;
in vec3 fragObjectLightDir;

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
    vec4 mainTexSample = sampleWorldColour(sMainTex, uv);
    mainTexSample = fbMonitor(sMainTex, uv, mainTexSample);
    if (!isFeatureEnabled(FEATURE_ENVMAP)) {
        if (isFeatureEnabled(FEATURE_HASHEDALPHATEST)) {
            hashedAlphaTest(mainTexSample.a, fragPosWorld.xyz);
        } else if (mainTexSample.a == 0.0) {
            discard;
        }
    }
    vec3 geomNormal = normalize(fragNormalWorld);
    vec3 normal = geomNormal;
    if (isFeatureEnabled(FEATURE_NORMALMAP)) {
        normal = normalFromNormalMap(sNormalMap, uv, fragTBN);
    } else if (isFeatureEnabled(FEATURE_BUMPMAP)) {
        normal = normalFromBumpMap(sBumpMapArray, uv, fragTBN);
    }
    vec3 viewPos = uCameraPosition.xyz - fragPosWorld.xyz;
    vec3 viewDir = normalize(viewPos);

    // Surface detail (Tier 4): generated normal and material maps. The
    // baked light (lightmap) and the per-vertex object light carry no
    // direction per pixel, so the mapped normal shades them against the
    // direction their light mostly comes from: the object lights' weighted
    // direction, or for baked light the surface normal tilted towards the
    // sky. Off, none of this runs.
    bool surfaceDetail = isFeatureEnabled(FEATURE_SURFACEDETAIL);
    float surfaceStrength = uSurfaceParams.x;
    float detail = 1.0;
    float roughness = 1.0;
    float specularHint = 0.0;
    vec3 keyDir = geomNormal;
    if (surfaceDetail) {
        if (isFeatureEnabled(FEATURE_NORMALMAP)) {
            normal = normalize(mix(geomNormal, normal, surfaceStrength));
        }
        if (isFeatureEnabled(FEATURE_MATERIALMAP)) {
            vec4 materialSample = texture(sMaterialMap, uv);
            roughness = materialSample.r;
            specularHint = materialSample.g;
        }
        // Baked light: the surface normal, tilted a little towards the sky
        // (and off-axis, so floors show relief too); always mostly along
        // the normal, so ceilings and walls get a stable direction.
        keyDir = (isFeatureEnabled(FEATURE_OBJECTLIGHTS) && dot(fragObjectLightDir, fragObjectLightDir) > 1e-8)
                     ? normalize(fragObjectLightDir)
                     : normalize(geomNormal + 0.5 * vec3(0.35, 0.25, 0.9));
        // Exactly 1 where the mapped normal is the vertex normal.
        detail = clamp((max(dot(normal, keyDir), 0.0) + 0.25) / (max(dot(geomNormal, keyDir), 0.0) + 0.25), 0.35, 1.6);
    }
    if (highWater) {
        normal = waterNormal(normal, geomNormal, ripple);
    }

    vec3 ambient = vec3(0.0);
    vec3 diffuse = uSelfIllumColor.rgb;
    vec3 keyLight = vec3(0.0);
    if (isFeatureEnabled(FEATURE_LIGHTMAP)) {
        vec4 lightmapSample = texture(sLightmap, fragUV2);
        diffuse += detail * telosLight(lightmapSample.rgb,fragPosWorld.xyz);
        keyLight += lightmapSample.rgb;
    } else if (!isFeatureEnabled(FEATURE_STATIC) && !isFeatureEnabled(FEATURE_OBJECTLIGHTS)) {
        ambient += uAmbientColor.rgb * uWorldAmbientColor.rgb;
    }
    if (isFeatureEnabled(FEATURE_OBJECTLIGHTS)) {
        // Lit per vertex in v_model (fixed-function look).
        ambient += (surfaceDetail ? mix(1.0, detail, 0.5) : 1.0) * fragObjectAmbient;
        diffuse += detail * fragObjectDiffuse;
        keyLight += fragObjectDiffuse;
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
    float shadow = isFeatureEnabled(FEATURE_SHADOWS)
                       ? getShadow(viewPos, fragPosWorld.xyz, surfaceDetail ? geomNormal : normal, sShadowMap, sShadowMapCube)
                       : 0.0;
    // Lighting is exact up to 1 (retail saturation); the headroom above it, up to
    // uLightClamp with tone mapping, is approached smoothly. A hard clamp let
    // several overlapping lights drive a surface to the ceiling, which the
    // curve then showed as a blown-out white patch (doors under a bolt's light).
    if (uWorldAmbientColor.w == 2.0 && !isFeatureEnabled(FEATURE_LIGHTMAP) &&
        (isFeatureEnabled(FEATURE_OBJECTLIGHTS) || isFeatureEnabled(FEATURE_HASHEDALPHATEST))) {
        float facing = max(dot(normalize(fragNormalWorld), vec3(.51,-.46,.72)),0.0);
        ambient += vec3(.19,.21,.23) + facing * vec3(.17,.14,.088);
    }
    vec3 litSum = ambient + (1.0 - shadow) * max(vec3(0.0), diffuse);
    float headroom = max(uLightClamp - 1.0, 1e-4);
    vec3 lit = min(litSum, vec3(1.0)) + headroom * (1.0 - exp(-max(litSum - 1.0, vec3(0.0)) / headroom));
    vec3 color = lit * mainTexSample.rgb;
    float envScale = 1.0;
    if (highWater) {
        envScale = waterReflectionScale(normal, viewDir);
    }
    if (surfaceDetail && isFeatureEnabled(FEATURE_MATERIALMAP)) {
        // A soft highlight from the key light, as sharp as the material is smooth.
        vec3 H = normalize(keyDir + viewDir);
        float shininess = exp2(mix(7.0, 2.0, roughness));
        float highlight = pow(max(dot(normal, H), 0.0), shininess) * mix(1.0, 0.2, roughness);
        color += (1.0 - shadow) * surfaceStrength * 0.6 * specularHint * highlight * min(keyLight, vec3(1.0));
        // Shiny parts reflect more, rough parts less.
        envScale *= mix(1.0, clamp((1.0 - 0.6 * roughness) * (0.5 + specularHint), 0.0, 1.5), surfaceStrength);
    }
    if (uForceSight.x > 0.5) {
        // Force Sight (upstream #356): the lit colour turns grey.
        color = forceSightGrey(color);
    } else if (isFeatureEnabled(FEATURE_ENVMAP)) {
        vec3 R = reflect(-viewDir, normal);
        vec4 envmapSample = sampleEnvMap(sEnvMap, sEnvMapCube, R);
        color += envmapSample.rgb * (1.0 - mainTexSample.a) * envScale;
    }
    if (isFeatureEnabled(FEATURE_FOG)) {
        float fog = getFog(fragPosWorld.xyz);
        color = mix(color, uFogColor.rgb, fog);
    }
    if (uWorldAmbientColor.w == 3.0 && isFeatureEnabled(FEATURE_LIGHTMAP)) {
        float range = length(fragPosWorld.xyz-uCameraPosition.xyz);
        float mist = .37*smoothstep(9.,95.,range);
        color=mix(color,vec3(.50,.59,.72),mist);
    }
    vec3 hilights = step(1e-4, uSelfIllumColor.rgb) * step(0.95, color) * color;
    // With reflections on, the alpha carries the env-map strength for the
    // SSR pass (which sets it back to 1); otherwise it is 1 as before.
    float reflectivity = isFeatureEnabled(FEATURE_ENVMAP) ? min(1.0, (1.0 - mainTexSample.a) * envScale) : 0.0;
    fragColor = vec4(color, uParticleParams.y > 0.5 ? reflectivity : 1.0);
    fragHilights = vec4(hilights, 1.0);
}
