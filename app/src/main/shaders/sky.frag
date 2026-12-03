#version 450

layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

const float PI = 3.14159265358979323846;

float rayleighPhase(float mu) {
    return 0.75*(1.0+mu*mu);
}

float miePhase(float mu,float g) {
    float g2=g*g;
    float d=max(1.0+g2-2.0*g*mu,0.001);
    return (1.0-g2)/(4.0*PI*d*sqrt(d));
}

void main() {
    // Screen-space viewing ray for the fixed demo camera. The sun direction
    // is expressed in the same space so its disc and atmospheric halo align.
    vec2 skyUV=vec2(uv.x,1.0-uv.y);
    vec3 viewDir=normalize(vec3(
        (skyUV.x-0.5)*2.1,
        (skyUV.y-0.52)*1.25,
        1.0
    ));
    vec3 sunDir=normalize(vec3((0.73-0.5)*2.1,(0.76-0.52)*1.25,1.0));

    float mu=clamp(dot(viewDir,sunDir),-1.0,1.0);
    float elevation=clamp(viewDir.y,-0.25,1.0);
    float zenith=smoothstep(-0.12,0.72,elevation);

    vec3 horizonColor=vec3(0.62,0.73,0.82);
    vec3 zenithColor=vec3(0.13,0.32,0.62);
    vec3 sky=mix(horizonColor,zenithColor,zenith);

    // Lightweight Rayleigh + Mie approximation; intentionally analytic so
    // it needs no cubemap, LUT, or extra descriptor and stays mobile-friendly.
    float opticalDepth=1.0/max(0.16,0.34+max(elevation,0.0));
    vec3 betaRayleigh=vec3(0.18,0.39,0.92);
    vec3 transmittance=exp(-betaRayleigh*opticalDepth*0.32);
    float rayleigh=rayleighPhase(mu);
    float mie=miePhase(mu,0.76);
    vec3 scattering=(vec3(0.24,0.48,1.0)*(1.0-transmittance)*rayleigh*0.28)
        +(vec3(1.0,0.76,0.52)*mie*0.065);
    sky+=scattering;

    float horizonHaze=exp(-pow((elevation+0.035)*7.0,2.0));
    sky=mix(sky,vec3(0.76,0.82,0.87),horizonHaze*0.20);

    float sunDisk=smoothstep(cos(radians(0.34)),cos(radians(0.22)),mu);
    float sunHalo=pow(max(mu,0.0),48.0)*0.26
        +pow(max(mu,0.0),12.0)*0.035;
    sky+=vec3(1.0,0.93,0.78)*(sunDisk*2.2+sunHalo);

    outColor=vec4(clamp(sky,0.0,1.0),1.0);
}
