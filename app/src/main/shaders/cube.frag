#version 450

layout(set=0,binding=0) uniform sampler2D shadowMap;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 baseColor;
layout(location=2) in vec3 worldPosition;
layout(location=3) in vec4 shadowPosition;
layout(location=4) in vec3 cameraPosition;
layout(location=0) out vec4 outColor;

// Recovered from the supplied Roblox mobile PBR fragment shader.
const float ROBLOX_ROUGHNESS_BIAS = 0.08900000154972076416015625;
const float ROBLOX_SPECULAR_GREEN_SCALE = 0.9110000133514404296875;
const float ROBLOX_LIGHTMAP_MULTIPLIER = 120.0;
const vec4 ROBLOX_BRDF_FIT_A = vec4(-1.0,-0.0275,-0.572,0.022);
const vec4 ROBLOX_BRDF_FIT_B = vec4(1.0,0.0425,1.04,-0.04);
const float ROBLOX_BRDF_EXPONENT = -9.28;
const float ROBLOX_BRDF_MIN_NDOTV = 0.0001;
const vec2 ROBLOX_BRDF_OUTPUT_SCALE = vec2(-1.04,1.04);
const float PI = 3.14159265358979323846;

// This demo has no Roblox material/light-grid/environment textures or CB0 buffers.
// These are explicit scene values, not claimed Roblox runtime defaults.
const float TEST_SPECULAR_MAP_GREEN = 0.18;
const float TEST_SHADOW_STRENGTH = 0.94;
const float TEST_SHADOW_SLOPE = 0.06;
const float TEST_SHADOW_MAP_STRENGTH = 0.90;
const float TEST_SKYLIGHT_VISIBILITY = 0.94;
const float TEST_LIGHTMAP_ALPHA = 0.0;
const float TEST_SKYLIGHT_X = 0.82;
const float TEST_EXPOSURE = 1.35;

vec2 integrateRobloxBrdfFit(float nDotV,float roughness) {
    vec4 fitted=ROBLOX_BRDF_FIT_A*roughness+ROBLOX_BRDF_FIT_B;
    float a=fitted.x;
    float fit=min(a*a,exp2(ROBLOX_BRDF_EXPONENT*max(ROBLOX_BRDF_MIN_NDOTV,nDotV)));
    return ROBLOX_BRDF_OUTPUT_SCALE*(fit*a+fitted.y)+fitted.zw;
}

// Roblox's extracted depth/strength attenuation expression, with slope bias
// and a small weighted PCF kernel to stabilize the standalone shadow map.
float shadowTap(vec2 uv,float receiverDepth,float bias) {
    vec2 stored=texture(shadowMap,uv).rg;
    float strength=clamp(TEST_SHADOW_STRENGTH
        +TEST_SHADOW_SLOPE*abs(receiverDepth-0.5),0.0,1.0);
    return (1.0-step(stored.x,receiverDepth-bias)
        *strength*stored.y)*TEST_SKYLIGHT_VISIBILITY;
}

float robloxShadow(vec4 clip,vec3 normal,vec3 lightDirection) {
    if(clip.w<=0.0) return 1.0;
    vec3 p=clip.xyz/clip.w;
    vec2 uv=p.xy*0.5+0.5;
    if(uv.x<=0.0||uv.x>=1.0||uv.y<=0.0||uv.y>=1.0||p.z<=0.0||p.z>=1.0)
        return 1.0;

    float nDotL=max(dot(normal,lightDirection),0.0);
    float bias=max(0.00018,0.00115*(1.0-nDotL));
    vec2 texel=1.35/vec2(textureSize(shadowMap,0));
    const float weights[3]=float[](1.0,2.0,1.0);
    float sum=0.0;
    for(int y=-1;y<=1;y++) {
        for(int x=-1;x<=1;x++) {
            sum+=shadowTap(uv+vec2(x,y)*texel,p.z,bias)
                *weights[x+1]*weights[y+1];
        }
    }
    return sum/16.0;
}

void main() {
    vec3 n=normalize(worldNormal);
    vec3 v=normalize(cameraPosition-worldPosition);
    vec3 l=normalize(vec3(-0.46,0.84,0.29));
    float nDotL=max(dot(n,l),0.0);
    float nDotV=max(dot(n,v),ROBLOX_BRDF_MIN_NDOTV);
    float roughness=clamp(ROBLOX_ROUGHNESS_BIAS
        +TEST_SPECULAR_MAP_GREEN*ROBLOX_SPECULAR_GREEN_SCALE,0.045,1.0);
    float visibility=robloxShadow(shadowPosition,n,l);

    // Port of the original shader's albedo-squared + direct/ambient lighting path.
    vec3 albedo=baseColor;
    vec3 albedoSquared=albedo*albedo;
    vec3 sunColor=vec3(1.0,0.96,0.88);
    vec3 directLight=sunColor*(0.92*nDotL);
    vec3 ambientA=vec3(0.105,0.125,0.155);
    vec3 ambientB=vec3(0.17,0.20,0.25);
    vec3 lightMap=vec3(0.0);
    vec3 skylightAmbient=ambientA+ambientB*TEST_SKYLIGHT_X;
    vec3 ambient=min(lightMap*(TEST_LIGHTMAP_ALPHA*ROBLOX_LIGHTMAP_MULTIPLIER)
        +skylightAmbient,vec3(0.72));
    vec3 diffuse=(directLight*visibility+ambient)*albedoSquared;

    // The original samples a prefiltered environment cube. This sky-gradient
    // approximation preserves its roughness/BRDF response without inventing a cubemap.
    vec3 reflected=reflect(-v,n);
    float skyLerp=clamp(reflected.y*0.5+0.5,0.0,1.0);
    vec3 environment=mix(vec3(0.20,0.31,0.48),
                         vec3(0.43,0.57,0.73),skyLerp);
    vec2 brdf=integrateRobloxBrdfFit(nDotV,roughness);
    vec3 envSpecular=environment*max(vec3(0.04)*brdf.x+brdf.y,vec3(0.0));
    vec3 materialSpecular=vec3(0.16,0.18,0.22)
        *mix(vec3(0.1),albedoSquared,vec3(0.24))
        *(0.42*visibility);
    vec3 shaded=diffuse+envSpecular+materialSpecular;

    // The source shader uses sqrt(clamp(linearColor * exposure, 0, 1)).
    outColor=vec4(sqrt(clamp(shaded*TEST_EXPOSURE,0.0,1.0)),1.0);
}
