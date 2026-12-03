#version 450

layout(set=0,binding=0) uniform sampler2D shadowMap;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 baseColor;
layout(location=2) in vec3 worldPosition;
layout(location=3) in vec4 shadowPosition;
layout(location=0) out vec4 outColor;

// Numeric PBR coefficients recovered from the supplied Roblox GLSL ES shader pack.
// Runtime constant buffers and original texture resources are not embedded here.
const float ROBLOX_ROUGHNESS_BIAS = 0.08900000154972076416015625;
const float ROBLOX_SPECULAR_GREEN_SCALE = 0.9110000133514404296875;
const float ROBLOX_LIGHTMAP_MULTIPLIER = 120.0;
const vec4 ROBLOX_BRDF_FIT_A = vec4(-1.0,-0.0274999998509883880615234375,
                                   -0.572000026702880859375,0.02199999988079071044921875);
const vec4 ROBLOX_BRDF_FIT_B = vec4(1.0,0.0425000004470348358154296875,
                                   1.03999996185302734375,-0.039999999105930328369140625);
const float ROBLOX_BRDF_EXPONENT = -9.27999973297119140625;
const float ROBLOX_BRDF_MIN_NDOTV = 0.0000999999974737875163555145;
const vec2 ROBLOX_BRDF_OUTPUT_SCALE = vec2(-1.03999996185302734375,1.03999996185302734375);
const float PI = 3.14159265358979323846;

// The cube has no SpecularMapTexture; this neutral input is a test value, not a Roblox default.
const float TEST_SPECULAR_MAP_GREEN = 0.5;
const float TEST_PLASTIC_ROUGHNESS = 0.40;
const float TEST_SHADOW_STRENGTH_BASE = 1.0;
const float TEST_SHADOW_STRENGTH_SLOPE = 0.0;
const float TEST_SKYLIGHT_VISIBILITY = 1.0;

float distributionGGX(vec3 n,vec3 h,float roughness) {
    float a=roughness*roughness, a2=a*a;
    float nDotH=max(dot(n,h),0.0);
    float d=nDotH*nDotH*(a2-1.0)+1.0;
    return a2/max(PI*d*d,0.0001);
}
float geometrySchlickGGX(float nDotV,float roughness) {
    float r=roughness+1.0, k=(r*r)/8.0;
    return nDotV/max(nDotV*(1.0-k)+k,0.0001);
}
vec3 fresnelSchlick(float cosine,vec3 f0) {
    return f0+(1.0-f0)*pow(clamp(1.0-cosine,0.0,1.0),5.0);
}

// Follows the original shader's sampled (depth,strength) visibility path.
// The CB0[29] bias/strength values are runtime data and cannot be copied as defaults.
float shadowSample(vec2 uv,float receiverDepth) {
    vec2 sampleRG=texture(shadowMap,uv).rg;
    float strength=clamp(TEST_SHADOW_STRENGTH_BASE
        +TEST_SHADOW_STRENGTH_SLOPE*abs(receiverDepth-0.5),0.0,1.0);
    // Port of the extracted Roblox PBR shadow equation:
    // (1 - step(storedDepth, receiverDepth) * strength * storedShadowStrength) * skylightVisibility.
    return (1.0-step(sampleRG.x,receiverDepth)*strength*sampleRG.y)*TEST_SKYLIGHT_VISIBILITY;
}
float shadowVisibility(vec4 clip) {
    if(clip.w<=0.0) return 1.0;
    vec3 p=clip.xyz/clip.w;
    vec2 uv=p.xy*0.5+0.5;
    if(uv.x<=0.0||uv.x>=1.0||uv.y<=0.0||uv.y>=1.0||p.z<=0.0||p.z>=1.0) return 1.0;
    vec2 texel=1.0/vec2(textureSize(shadowMap,0));
    float visibility=0.0;
    for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++)
        visibility+=shadowSample(uv+vec2(x,y)*texel,p.z);
    return visibility/9.0;
}
vec2 integrateRobloxBrdfFit(float nDotV,float roughness) {
    vec4 fitted=ROBLOX_BRDF_FIT_A*roughness+ROBLOX_BRDF_FIT_B;
    float a=fitted.x;
    float fit=min(a*a,exp2(ROBLOX_BRDF_EXPONENT*max(ROBLOX_BRDF_MIN_NDOTV,nDotV)));
    return ROBLOX_BRDF_OUTPUT_SCALE*(fit*a+fitted.y)+fitted.zw;
}
void main() {
    vec3 n=normalize(worldNormal);
    vec3 l=normalize(vec3(-0.50,0.82,0.38));
    vec3 v=normalize(vec3(3.4,3.15,7.0)-worldPosition);
    vec3 h=normalize(v+l);
    float roughness=clamp(ROBLOX_ROUGHNESS_BIAS
        +TEST_SPECULAR_MAP_GREEN*ROBLOX_SPECULAR_GREEN_SCALE,0.045,1.0);
    float nDotL=max(dot(n,l),0.0), nDotV=max(dot(n,v),0.0);
    vec3 f0=vec3(0.04);
    vec3 f=fresnelSchlick(max(dot(h,v),0.0),f0);
    float d=distributionGGX(n,h,roughness);
    float g=geometrySchlickGGX(nDotV,roughness)*geometrySchlickGGX(nDotL,roughness);
    vec3 specular=(d*g*f)/max(4.0*nDotV*nDotL,0.001);
    vec3 diffuse=(vec3(1.0)-f)*baseColor/PI;

    float visibility=shadowVisibility(shadowPosition);
    vec3 directRadiance=vec3(1.0,0.96,0.90)*1.35;
    vec3 ambient=baseColor*vec3(0.17,0.18,0.20);
    vec2 brdf=integrateRobloxBrdfFit(nDotV,roughness);
    float envLod=clamp(roughness*5.0,0.0,5.0);
    vec3 env=mix(vec3(0.28,0.30,0.34),vec3(0.055,0.060,0.070),envLod/5.0);
    vec3 envSpecular=env*(f0*brdf.x+brdf.y);

    // The isolated demo has no LightMapTexture or LightGridSkylightTexture.
    // The extracted 120.0 multiplier is documented but not applied to invented light-grid data.
    vec3 shaded=ambient+envSpecular+(diffuse+specular)*directRadiance*nDotL*visibility;
    vec3 mapped=shaded/(shaded+vec3(1.0));
    mapped=pow(max(mapped,vec3(0.0)),vec3(1.0/2.2));
    outColor=vec4(mapped,1.0);
}
