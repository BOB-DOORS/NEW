#version 450
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 baseColor;
layout(location=2) in vec3 worldPosition;
layout(location=0) out vec4 outColor;

// Public Roblox material-reference baseline only, not proprietary renderer constants.
// Matte Plastic: roughness 0.40, metalness 0.00.
const float MATERIAL_ROUGHNESS=0.40;
const float MATERIAL_METALNESS=0.00;
const float PI=3.14159265359;
float distributionGGX(vec3 n,vec3 h,float r) {
    float a=r*r, a2=a*a, nh=max(dot(n,h),0.0), q=nh*nh;
    float d=q*(a2-1.0)+1.0;
    return a2/max(PI*d*d,0.0001);
}
float geometrySchlick(float nv,float r) {
    float k=(r+1.0)*(r+1.0)/8.0;
    return nv/max(nv*(1.0-k)+k,0.0001);
}
vec3 fresnelSchlick(float c,vec3 f0) {
    return f0+(1.0-f0)*pow(clamp(1.0-c,0.0,1.0),5.0);
}
void main() {
    vec3 n=normalize(worldNormal);
    vec3 l=normalize(vec3(-0.38,0.82,0.42));
    vec3 v=normalize(vec3(0.0,0.0,5.0)-worldPosition);
    vec3 h=normalize(v+l);
    vec3 albedo=max(baseColor,vec3(0.0));
    float roughness=clamp(MATERIAL_ROUGHNESS,0.045,1.0);
    float metalness=MATERIAL_METALNESS;
    vec3 f0=mix(vec3(0.04),albedo,metalness);
    float d=distributionGGX(n,h,roughness);
    float g=geometrySchlick(max(dot(n,v),0.0),roughness)
           *geometrySchlick(max(dot(n,l),0.0),roughness);
    vec3 f=fresnelSchlick(max(dot(h,v),0.0),f0);
    vec3 spec=(d*g*f)/max(4.0*max(dot(n,v),0.0)*max(dot(n,l),0.0),0.001);
    vec3 kd=(vec3(1.0)-f)*(1.0-metalness);
    vec3 diffuse=kd*albedo/PI;
    float ndl=max(dot(n,l),0.0);
    vec3 key=vec3(1.0,0.94,0.84)*1.65;
    vec3 ambient=albedo*vec3(0.22,0.24,0.29);
    vec3 hdr=ambient+(diffuse+spec)*key*ndl;
    vec3 mapped=hdr/(hdr+vec3(1.0));
    mapped=pow(max(mapped,vec3(0.0)),vec3(1.0/2.2));
    outColor=vec4(mapped,1.0);
}
