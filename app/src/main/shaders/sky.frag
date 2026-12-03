#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
void main() {
    vec2 skyUV=vec2(uv.x,1.0-uv.y);
    float h=clamp(skyUV.y,0.0,1.0);
    float upper=smoothstep(0.02,0.96,h);
    vec3 horizon=vec3(0.68,0.79,0.88);
    vec3 zenith=vec3(0.17,0.39,0.69);
    vec3 sky=mix(horizon,zenith,upper);
    float haze=exp(-pow((h-0.08)*8.0,2.0));
    sky=mix(sky,vec3(0.78,0.84,0.89),haze*0.22);
    vec2 sunUV=skyUV-vec2(0.73,0.76);
    float d=length(sunUV*vec2(1.7,1.0));
    float disc=1.0-smoothstep(0.012,0.019,d);
    float glow=exp(-d*24.0)*0.24;
    sky=mix(sky,vec3(1.0,0.97,0.88),disc);
    sky+=vec3(1.0,0.83,0.63)*glow;
    outColor=vec4(clamp(sky,0.0,1.0),1.0);
}
