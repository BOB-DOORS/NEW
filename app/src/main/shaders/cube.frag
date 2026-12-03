#version 450

layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 worldPosition;
layout(location=0) out vec4 outColor;

// Numeric coefficients verified in the supplied Roblox shaders_glsles3.pack.
// The demo reconstructs the relevant PBR math; it is not Roblox's full shader.
const float ROBLOX_SPECULAR_ROUGHNESS_BIAS = 0.08900000154972076416015625;
const float ROBLOX_SPECULAR_ROUGHNESS_SCALE = 0.9110000133514404296875;
const float ROBLOX_ENV_ROUGHNESS_LOD_SCALE = 1.58823525905609130859375;
const float ROBLOX_LIGHT_GRID_MULTIPLIER = 120.0;
const vec4 ROBLOX_BRDF_FIT_A = vec4(-1.0, -0.0274999998509883880615234375,
                                   -0.572000026702880859375,
                                    0.02199999988079071044921875);
const vec4 ROBLOX_BRDF_FIT_B = vec4(1.0, 0.0425000004470348358154296875,
                                   1.03999996185302734375,
                                  -0.039999999105930328369140625);
const float ROBLOX_BRDF_MIN_NDOTV = 0.0000999999974737875163555145;
const float ROBLOX_BRDF_EXPONENT = -9.27999973297119140625;
const vec2 ROBLOX_BRDF_OUTPUT_SCALE = vec2(-1.03999996185302734375,
                                            1.03999996185302734375);
const float PI = 3.14159265358979323846;

// There is no SpecularMapTexture in this gray-cube test. 0.5 is a neutral
// synthetic green-channel input, not a claimed Roblox default material value.
const float TEST_SPECULAR_MAP_GREEN = 0.5;
const vec3 TEST_ALBEDO = vec3(0.52);

float distributionGGX(vec3 n, vec3 h, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float nDotH = max(dot(n,h),0.0);
    float denominator = nDotH*nDotH*(a2-1.0)+1.0;
    return a2/max(PI*denominator*denominator,0.0001);
}

float geometrySchlickGGX(float nDotV, float roughness) {
    float r=roughness+1.0;
    float k=(r*r)/8.0;
    return nDotV/max(nDotV*(1.0-k)+k,0.0001);
}

vec3 fresnelSchlick(float cosine, vec3 f0) {
    return f0+(1.0-f0)*pow(clamp(1.0-cosine,0.0,1.0),5.0);
}

// The coefficient vectors and fit curve are copied numerically from the
// official GLSL shader pack. The surrounding Vulkan BRDF is independently written.
vec2 integrateRobloxBrdfFit(float nDotV, float roughness) {
    vec4 fitted=ROBLOX_BRDF_FIT_A*roughness+ROBLOX_BRDF_FIT_B;
    float a=fitted.x;
    float edge=max(ROBLOX_BRDF_MIN_NDOTV,nDotV);
    float correction=min(a*a,exp2(ROBLOX_BRDF_EXPONENT*edge));
    return clamp(ROBLOX_BRDF_OUTPUT_SCALE*(correction*a+fitted.y)+fitted.zw,
                 vec2(0.0),vec2(1.0));
}

void main() {
    vec3 n=normalize(worldNormal);
    vec3 l=normalize(vec3(-0.38,0.82,0.42)); // demo key-light direction
    vec3 v=normalize(vec3(0.0,0.0,5.2)-worldPosition);
    vec3 h=normalize(v+l);

    float roughness=clamp(ROBLOX_SPECULAR_ROUGHNESS_BIAS
                         +TEST_SPECULAR_MAP_GREEN*ROBLOX_SPECULAR_ROUGHNESS_SCALE,
                         0.045,1.0);
    float nDotL=max(dot(n,l),0.0);
    float nDotV=max(dot(n,v),0.0);
    vec3 f0=vec3(0.04);
    vec3 f=fresnelSchlick(max(dot(h,v),0.0),f0);
    float d=distributionGGX(n,h,roughness);
    float g=geometrySchlickGGX(nDotV,roughness)
           *geometrySchlickGGX(nDotL,roughness);
    vec3 specular=(d*g*f)/max(4.0*nDotV*nDotL,0.001);
    vec3 diffuse=(vec3(1.0)-f)*TEST_ALBEDO/PI;

    // A small analytic environment is used instead of Roblox's environment
    // cubemap. The actual cubemap LOD multiplier is retained in this test.
    float environmentLod=clamp(roughness*ROBLOX_ENV_ROUGHNESS_LOD_SCALE,0.0,1.0);
    vec3 environmentRadiance=mix(vec3(0.30,0.32,0.35),
                                 vec3(0.055,0.060,0.070),environmentLod);
    vec2 brdfFit=integrateRobloxBrdfFit(nDotV,roughness);
    vec3 environmentSpecular=environmentRadiance*(f0*brdfFit.x+brdfFit.y);

    // The official 120.0 scale applies to its LightMapTexture contribution.
    // This isolated cube has no light-grid texture, so that path is not sampled.
    const float keepRobloxLightGridScale=ROBLOX_LIGHT_GRID_MULTIPLIER;
    vec3 ambient=TEST_ALBEDO*vec3(0.16,0.17,0.19)
                +environmentSpecular;
    vec3 keyRadiance=vec3(1.0,0.96,0.90)*1.25;
    vec3 hdr=ambient+(diffuse+specular)*keyRadiance*nDotL;

    // Display transform is a demo approximation; Roblox post-processing is absent.
    vec3 mapped=hdr/(hdr+vec3(1.0));
    mapped=pow(max(mapped,vec3(0.0)),vec3(1.0/2.2));
    outColor=vec4(mapped,1.0);
}
