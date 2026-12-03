#version 450

layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

layout(push_constant) uniform SkyData {
    vec4 cameraRight;
    vec4 cameraUp;
    vec4 cameraForward;
    vec4 lens;
    vec4 sunDirection;
} sky;

const float PI=3.14159265358979323846;

float hash21(vec2 p) {
    p=fract(p*vec2(123.34,456.21));
    p+=dot(p,p+34.345);
    return fract(p.x*p.y);
}

float noise2(vec2 p) {
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.0-2.0*f);
    float a=hash21(i);
    float b=hash21(i+vec2(1.0,0.0));
    float c=hash21(i+vec2(0.0,1.0));
    float d=hash21(i+vec2(1.0,1.0));
    return mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
}

float cloudFbm(vec2 p) {
    float value=0.0,weight=0.57;
    for(int i=0;i<3;i++) {
        value+=noise2(p)*weight;
        p=p*2.03+vec2(17.1,9.2);
        weight*=0.5;
    }
    return value/0.99875;
}

float rayleighPhase(float mu) {
    return 0.75*(1.0+mu*mu);
}

float miePhase(float mu,float g) {
    float g2=g*g;
    float d=max(1.0+g2-2.0*g*mu,0.001);
    return (1.0-g2)/(4.0*PI*d*sqrt(d));
}

vec3 acesToneMap(vec3 x) {
    return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0);
}

void main() {
    float aspect=max(sky.lens.y,0.01);
    float tanHalfFov=max(sky.lens.x,0.001);
    vec2 screen=vec2((uv.x*2.0-1.0)*aspect*tanHalfFov,
                     (1.0-uv.y*2.0)*tanHalfFov);
    vec3 ray=normalize(sky.cameraForward.xyz
        +sky.cameraRight.xyz*screen.x
        +sky.cameraUp.xyz*screen.y);
    vec3 sunDir=normalize(sky.sunDirection.xyz);

    float mu=clamp(dot(ray,sunDir),-1.0,1.0);
    float elevation=clamp(ray.y,-0.25,1.0);
    float zenith=smoothstep(-0.12,0.72,elevation);
    vec3 horizonColor=vec3(0.62,0.73,0.82);
    vec3 zenithColor=vec3(0.13,0.32,0.62);
    vec3 skyColor=mix(horizonColor,zenithColor,zenith);

    float opticalDepth=1.0/max(0.16,0.34+max(elevation,0.0));
    vec3 betaRayleigh=vec3(0.18,0.39,0.92);
    vec3 transmittance=exp(-betaRayleigh*opticalDepth*0.32);
    float rayleigh=rayleighPhase(mu);
    float mie=miePhase(mu,0.76);
    vec3 scattering=(vec3(0.24,0.48,1.0)*(1.0-transmittance)*rayleigh*0.28)
        +(vec3(1.0,0.76,0.52)*mie*0.065);
    skyColor+=scattering;

    float horizonHaze=exp(-pow((elevation+0.035)*7.0,2.0));
    skyColor=mix(skyColor,vec3(0.76,0.82,0.87),horizonHaze*0.20);
    float sunDisk=smoothstep(cos(radians(0.34)),cos(radians(0.22)),mu);
    float sunHalo=pow(max(mu,0.0),48.0)*0.26
        +pow(max(mu,0.0),12.0)*0.035
        +pow(max(mu,0.0),5.0)*0.012;
    skyColor+=vec3(1.0,0.93,0.78)*(sunDisk*2.2+sunHalo);

    vec3 helper=abs(sunDir.y)>0.94?vec3(1.0,0.0,0.0):vec3(0.0,1.0,0.0);
    vec3 sunTangent=normalize(cross(helper,sunDir));
    vec3 sunBitangent=cross(sunDir,sunTangent);
    vec3 sunDelta=ray-sunDir;
    float sunRadius=length(sunDelta);
    float sunAngle=atan(dot(sunDelta,sunBitangent),dot(sunDelta,sunTangent));
    float shaftNoise=noise2(vec2(sunAngle*2.1, sunRadius*4.0+sky.lens.z*0.03));
    float shaftPattern=pow(max(sin(sunAngle*29.0+shaftNoise*2.4),0.0),18.0);
    float sunShafts=shaftPattern*exp(-sunRadius*2.2)
        *smoothstep(0.025,0.13,sunRadius)*0.11;
    skyColor+=vec3(1.0,0.83,0.61)*sunShafts;

    vec2 cloudUV=ray.xz*(0.18/max(ray.y,0.10))*2.4;
    cloudUV+=vec2(sky.lens.z*0.008,sky.lens.z*0.0025);
    float cloudBase=cloudFbm(cloudUV);
    float cloudDetail=noise2(cloudUV*5.3+vec2(3.7,8.1));
    float cloudShape=mix(cloudBase,cloudDetail,0.19);
    float cloudMask=smoothstep(sky.lens.w-0.13,sky.lens.w+0.12,cloudShape);
    float cloudHorizon=smoothstep(-0.045,0.15,ray.y);
    float cloudZenith=1.0-0.58*smoothstep(0.76,0.98,ray.y);
    float cloudAlpha=cloudMask*cloudHorizon*cloudZenith*0.92;
    float sunHeight=clamp(sunDir.y*0.65+0.35,0.0,1.0);
    float cloudLighting=0.58+0.36*max(dot(normalize(vec3(ray.x,0.25,ray.z)),sunDir),0.0);
    vec3 cloudShadow=mix(vec3(0.25,0.32,0.42),vec3(0.43,0.49,0.57),sunHeight);
    vec3 cloudLit=vec3(0.94,0.96,1.0)*cloudLighting;
    vec3 cloudColor=mix(cloudShadow,cloudLit,0.70+0.30*sunHeight);
    skyColor=mix(skyColor,cloudColor,cloudAlpha);

    outColor=vec4(pow(acesToneMap(max(skyColor,vec3(0.0))),vec3(1.0/2.2)),1.0);
}
