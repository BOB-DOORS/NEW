#version 450

layout(location=0) out vec4 outShadow;

void main() {
    float depth=gl_FragCoord.z;
    float dx=dFdx(depth);
    float dy=dFdy(depth);
    float variance=0.25*(dx*dx+dy*dy);
    outShadow=vec4(depth,depth*depth+variance,0.0,1.0);
}
