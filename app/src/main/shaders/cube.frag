#version 450

layout(set=0,binding=0) uniform sampler2D shadowMap;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 baseColor;
layout(location=2) in vec3 worldPosition;
layout(location=3) in vec4 shadowPosition;
layout(location=4) in vec3 cameraPosition;
layout(location=0) out vec4 outColor;

// Constants recovered from the supplied Roblox mobile PBR shader.
const float ROBLOX_ROUGHNESS_BIAS = 0.08900000154972076416015625;
const float ROBLOX_SPECULAR_GREEN_SCALE = 0.9110000133514404296875;
const float ROBLOX_LIGHTMAP_MULTIPLIER = 120.0;
const vec4 ROBLOX_BRDF_FIT_A = vec4(-1.0,-0.0275,-0.572,0.022);
const vec4 ROBLOX_BRDF_FIT_B = vec4(1.0,0.0425,1.04,-0.04);
const float ROBLOX_BRDF_EXPONENT = -9.28;
const float ROBLOX_BRDF_MIN_NDOTV = 0.0001;
const vec2 ROBLOX_BRDF_OUTPUT_SCALE = vec2(-1.04,1.04);
const float PI = 3.14159265358979323846;

// This standalone scene does not have Roblox's runtime light-grid,
// environment-cubemap or material-map bindings. These remain explicit inputs.
const float TEST_SPECULAR_MAP_GREEN = 0.18;
const float TEST_SHADOW_STRENGTH = 0.94;
const float TEST_SHADOW_SLOPE = 0.06;
const float TEST_SKYLIGHT_VISIBILITY = 0.94;
const float TEST_SKYLIGHT_X = 0.82;
const float TEST_EXPOSURE = 1.35;
const float TEST_METALLIC = 0.0;

vec2 integrateRobloxBrdfFit(float nDotV,float roughness) {
    vec4 fitted=ROBLOX_BRDF_FIT_A*roughness+ROBLOX_BRDF_FIT_B;
    float a=fitted.x;
    float fit=min(a*a,exp2(ROBLOX_BRDF_EXPONENT*max(ROBLOX_BRDF_MIN_NDOTV,nDotV)));
    return ROBLOX_BRDF_OUTPUT_SCALE*(fit*a+fitted.y)+fitted.zw;
}

vec3 fresnelSchlick(float cosTheta,vec3 f0) {
    float f=pow(clamp(1.0-cosTheta,0.0,1.0),5.0);
    return f0+(1.0-f0)*f;
}

vec3 fresnelSchlickRoughness(float cosTheta,vec3 f0,float roughness) {
    float f=pow(clamp(1.0-cosTheta,0.0,1.0),5.0);
    return f0+(max(vec3(1.0-roughness),f0)-f0)*f;
}

float distributionGGX(float nDotH,float roughness) {
    float a=roughness*roughness;
    float a2=a*a;
    float d=nDotH*nDotH*(a2-1.0)+1.0;
    return a2/max(PI*d*d,0.000001);
}

float geometrySchlickGGX(float nDotX,float roughness) {
    float r=roughness+1.0;
    float k=(r*r)*0.125;
    return nDotX/max(nDotX*(1.0-k)+k,0.0001);
}

float geometrySmith(float nDotV,float nDotL,float roughness) {
    return geometrySchlickGGX(nDotV,roughness)
        *geometrySchlickGGX(nDotL,roughness);
}

// Roblox's extracted depth/strength attenuation expression, retained for the
// standalone shadow target. A weighted 3x3 kernel reduces map-edge aliasing.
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
    vec2 texel=1.25/vec2(textureSize(shadowMap,0));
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
    vec3 h=normalize(v+l);

    float nDotL=max(dot(n,l),0.0);
    float nDotV=max(dot(n,v),ROBLOX_BRDF_MIN_NDOTV);
    float nDotH=max(dot(n,h),0.0);
    float vDotH=max(dot(v,h),0.0);
    float roughness=clamp(ROBLOX_ROUGHNESS_BIAS
        +TEST_SPECULAR_MAP_GREEN*ROBLOX_SPECULAR_GREEN_SCALE,0.045,1.0);
    float visibility=robloxShadow(shadowPosition,n,l);

    // Roblox's source shader uses gamma-2 linearisation for its material path.
    vec3 albedo=baseColor*baseColor;
    vec3 f0=mix(vec3(0.04),albedo,TEST_METALLIC);
    vec3 fresnel=fresnelSchlick(vDotH,f0);
    float distribution=distributionGGX(nDotH,roughness);
    float geometry=geometrySmith(nDotV,nDotL,roughness);
    vec3 specular=distribution*geometry*fresnel
        /max(4.0*nDotV*nDotL,0.0001);
    vec3 diffuseWeight=(1.0-fresnel)*(1.0-TEST_METALLIC);
    vec3 diffuse=diffuseWeight*albedo/PI;

    vec3 sunColor=vec3(1.0,0.96,0.88);
    vec3 direct=(diffuse+specular)*sunColor*(2.4*nDotL*visibility);

    // Low-frequency ambient is the scene's approximation of Roblox's
    // Ambient + OutdoorAmbient x sky visibility term.
    vec3 ambientA=vec3(0.105,0.125,0.155);
    vec3 ambientB=vec3(0.17,0.20,0.25);
    vec3 ambientIrradiance=ambientA+ambientB*TEST_SKYLIGHT_X;
    vec3 ambientFresnel=fresnelSchlickRoughness(nDotV,f0,roughness);
    vec3 ambientDiffuse=(1.0-ambientFresnel)
        *(1.0-TEST_METALLIC)*albedo*ambientIrradiance;

    // The original Roblox path samples a prefiltered environment cube. This
    // direction-aware sky approximation keeps roughness and BRDF response.
    vec3 reflected=reflect(-v,n);
    float skyLerp=clamp(reflected.y*0.5+0.5,0.0,1.0);
    vec3 environment=mix(vec3(0.20,0.31,0.48),
                         vec3(0.43,0.57,0.73),skyLerp);
    vec2 brdf=integrateRobloxBrdfFit(nDotV,roughness);
    vec3 envSpecular=environment*max(f0*brdf.x+brdf.y,vec3(0.0));
    vec3 shaded=direct+ambientDiffuse+envSpecular*0.72;

    // The source shader's display conversion is sqrt(clamp(linear * exposure)).
    outColor=vec4(sqrt(clamp(shaded*TEST_EXPOSURE,0.0,1.0)),1.0);
}
