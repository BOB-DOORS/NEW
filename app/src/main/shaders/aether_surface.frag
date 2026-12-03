#version 450

layout(set=0,binding=0) uniform sampler2D shadowMap;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec3 baseColor;
layout(location=2) in vec3 worldPosition;
layout(location=3) in vec4 shadowPosition;
layout(location=4) in vec3 cameraPosition;
layout(location=5) in vec2 materialParams;
layout(location=0) out vec4 outColor;

const float PI=3.14159265358979323846;
const float SHADOW_STRENGTH=0.94;
const float SKYLIGHT_VISIBILITY=0.94;
const float EXPOSURE=1.25;

float distributionGGX(float nDotH,float roughness) {
    float a=roughness*roughness;
    float a2=a*a;
    float d=nDotH*nDotH*(a2-1.0)+1.0;
    return a2/max(PI*d*d,0.000001);
}

float geometrySchlick(float nDotX,float roughness) {
    float r=roughness+1.0;
    float k=r*r*0.125;
    return nDotX/max(nDotX*(1.0-k)+k,0.0001);
}

float geometrySmith(float nDotV,float nDotL,float roughness) {
    return geometrySchlick(nDotV,roughness)*geometrySchlick(nDotL,roughness);
}

vec3 fresnelSchlick(float cosTheta,vec3 f0) {
    float f=pow(clamp(1.0-cosTheta,0.0,1.0),5.0);
    return f0+(1.0-f0)*f;
}

vec3 fresnelRoughness(float cosTheta,vec3 f0,float roughness) {
    float f=pow(clamp(1.0-cosTheta,0.0,1.0),5.0);
    return f0+(max(vec3(1.0-roughness),f0)-f0)*f;
}

float chebyshev(float receiverDepth,float mean,float secondMoment) {
    if(receiverDepth<=mean) return 1.0;
    float variance=max(secondMoment-mean*mean,0.00035);
    float delta=receiverDepth-mean;
    float probability=variance/(variance+delta*delta);
    return clamp((probability-0.12)/0.88,0.0,1.0);
}

float filteredShadow(vec4 clip,vec3 normal,vec3 lightDirection) {
    if(clip.w<=0.0) return 1.0;
    vec3 p=clip.xyz/clip.w;
    vec2 uv=p.xy*0.5+0.5;
    if(uv.x<=0.0||uv.x>=1.0||uv.y<=0.0||uv.y>=1.0||p.z<=0.0||p.z>=1.0)
        return 1.0;

    float nDotL=max(dot(normal,lightDirection),0.0);
    float bias=max(0.00018,0.00115*(1.0-nDotL));
    vec2 texel=1.25/vec2(textureSize(shadowMap,0));
    const float weights[3]=float[](1.0,2.0,1.0);
    vec2 moments=vec2(0.0);
    for(int y=-1;y<=1;y++) {
        for(int x=-1;x<=1;x++) {
            moments+=texture(shadowMap,uv+vec2(x,y)*texel).rg
                *(weights[x+1]*weights[y+1]);
        }
    }
    moments/=16.0;
    float visibility=chebyshev(p.z-bias,moments.x,moments.y);
    return mix(1.0,visibility,SHADOW_STRENGTH*SKYLIGHT_VISIBILITY);
}

vec3 environmentSky(vec3 direction,vec3 sunDirection) {
    float elevation=clamp(direction.y,-0.15,1.0);
    float horizon=smoothstep(-0.10,0.78,elevation);
    vec3 color=mix(vec3(0.20,0.31,0.48),vec3(0.13,0.32,0.62),horizon);
    float mu=max(dot(normalize(direction),sunDirection),0.0);
    color+=vec3(1.0,0.86,0.68)
        *(pow(mu,40.0)*0.16+pow(mu,10.0)*0.018);
    return color;
}

vec3 acesToneMap(vec3 x) {
    return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0);
}

void main() {
    vec3 n=normalize(worldNormal);
    vec3 v=normalize(cameraPosition-worldPosition);
    vec3 l=normalize(vec3(-0.46,0.84,0.29));
    vec3 h=normalize(v+l);

    float nDotL=max(dot(n,l),0.0);
    float nDotV=max(dot(n,v),0.0001);
    float nDotH=max(dot(n,h),0.0);
    float vDotH=max(dot(v,h),0.0);
    float roughness=clamp(materialParams.x,0.045,1.0);
    float metallic=clamp(materialParams.y,0.0,1.0);

    vec3 albedo=baseColor*baseColor;
    vec3 f0=mix(vec3(0.04),albedo,metallic);
    vec3 fresnel=fresnelSchlick(vDotH,f0);
    float distribution=distributionGGX(nDotH,roughness);
    float geometry=geometrySmith(nDotV,nDotL,roughness);
    vec3 specular=distribution*geometry*fresnel
        /max(4.0*nDotV*nDotL,0.0001);
    vec3 diffuse=(1.0-fresnel)*(1.0-metallic)*albedo/PI;

    float visibility=filteredShadow(shadowPosition,n,l);
    vec3 sunColor=vec3(1.0,0.96,0.88);
    vec3 direct=(diffuse+specular)*sunColor*(2.25*nDotL*visibility);

    vec3 ambientA=vec3(0.105,0.125,0.155);
    vec3 ambientB=vec3(0.17,0.20,0.25);
    vec3 ambient=(1.0-fresnelRoughness(nDotV,f0,roughness))
        *(1.0-metallic)*albedo*(ambientA+ambientB*0.82);

    vec3 reflected=reflect(-v,n);
    vec3 environment=environmentSky(reflected,l);
    vec3 environmentSpecular=environment*fresnelRoughness(nDotV,f0,roughness)
        *(1.0-0.55*roughness);
    vec3 shaded=(direct+ambient+environmentSpecular*0.72)*EXPOSURE;
    outColor=vec4(pow(acesToneMap(max(shaded,vec3(0.0))),vec3(1.0/2.2)),1.0);
}
